// Makes Content/Places/<id>.json from OpenStreetMap and open elevation tiles.
// node fetch_place.js --id paraty --name "Paraty, Brazil" --lat -23.219 --lon -44.713 [--size 1600] [--biome desert|snow|jungle|temperate] [--exact]
// Without --exact the middle moves to where most houses are, at most 700 m away. Raw answers stay in cache/, so a second run asks nobody.
'use strict';
const L = require('./lib.js');
const { fs, path, KIND, COVER } = L;

const args = {};
for (let i = 2; i < process.argv.length; i++) {
	const key = process.argv[i].replace(/^--/, '');
	args[key] = process.argv[i + 1] === undefined || process.argv[i + 1].startsWith('--') ? true : process.argv[++i];
}
const id = String(args.id || ''), name = args.name, lat0 = Number(args.lat), lon0 = Number(args.lon), size = Number(args.size || 1600);
if (!/^[a-z0-9_]+$/.test(id) || typeof name !== 'string' || !Number.isFinite(lat0) || !Number.isFinite(lon0) || !(size >= 600 && size <= 3000)) {
	console.error('Usage: node fetch_place.js --id small_letters --name "Town, Country" --lat 0.0 --lon 0.0 [--size 1600] [--biome desert|snow|jungle|temperate] [--exact]');
	process.exit(1);
}
const biome = ['desert', 'snow', 'jungle', 'temperate'].includes(args.biome) ? args.biome : 'temperate';
const AGENT = 'lowpoly-map-builder/1.0', CACHE = path.join(__dirname, 'cache');
const half = size / 2, nearHalf = Math.ceil((half + 400) / L.FAR_STEP) * L.FAR_STEP, WANDER = args.exact ? 0 : 700;
const M_LAT = 111320;

async function cached(file, get) {
	const full = path.join(CACHE, file);
	if (fs.existsSync(full)) return fs.readFileSync(full);
	const data = await get();
	fs.mkdirSync(path.dirname(full), { recursive: true });
	fs.writeFileSync(full, data);
	return data;
}

async function mapData() {
	const box = (r) => { const a = r / M_LAT, b = r / (M_LAT * Math.cos((lat0 * Math.PI) / 180)); return [lat0 - a, lon0 - b, lat0 + a, lon0 + b].map((v) => v.toFixed(5)).join(','); };
	const near = box(nearHalf + WANDER), town = box(half + WANDER), wide = box(L.FAR_HALF + WANDER);
	const query = `[out:json][timeout:170];(way[building](${town});relation[building][type=multipolygon](${town});way[highway](${near});way[natural~"^(water|wood|scrub|beach|sand|bare_rock|scree|wetland|grassland)$"](${near});relation[natural~"^(water|wood)$"](${near});way[waterway~"^(riverbank|river|stream|canal)$"](${near});way[landuse~"^(forest|grass|meadow|farmland|orchard|farmyard|recreation_ground|cemetery|vineyard|plant_nursery)$"](${near});relation[landuse~"^(forest|farmland|orchard)$"](${near});way[leisure~"^(park|garden|pitch|golf_course)$"](${near});node[natural=tree](${near});way[natural=coastline](${wide}););out geom;`;
	const key = `${id}_${L.hash(query).toString(16)}.json`;
	return JSON.parse(await cached(key, async () => {
		console.log('Asking Overpass, this can take a minute');
		for (let turn = 0; ; turn++) {
			const answer = await fetch('https://overpass-api.de/api/interpreter', { method: 'POST', headers: { 'User-Agent': AGENT, 'Content-Type': 'application/x-www-form-urlencoded', Accept: '*/*' }, body: 'data=' + encodeURIComponent(query) });
			const text = await answer.text();
			if (answer.ok && text.startsWith('{') && !/"remark":\s*"runtime error/.test(text)) return text;
			if (turn >= 3 || ![200, 429, 504].includes(answer.status)) throw new Error(`Overpass: ${answer.status} ${text.slice(0, 300)}`);
			console.log(`Overpass is busy (${answer.status}), waiting`);
			await new Promise((r) => setTimeout(r, 30000 * (turn + 1)));
		}
	}));
}

/** Height above the sea at any point, from tiles with about this many metres to a pixel. */
async function heights(lat, lon, reach, want) {
	const across = 156543.03 * Math.cos((lat * Math.PI) / 180);
	const z = L.clamp(Math.round(Math.log2(across / want)), 6, 14), n = 2 ** z * 256;
	const px = (a, o) => [((o + 180) / 360) * n, ((1 - Math.asinh(Math.tan((a * Math.PI) / 180)) / Math.PI) / 2) * n];
	const cosLat = M_LAT * Math.cos((lat * Math.PI) / 180);
	const at = (x, y) => px(lat + x / M_LAT, lon + y / cosLat);
	const [x0, y1] = at(-reach, -reach), [x1, y0] = at(reach, reach);
	const tiles = new Map(), jobs = [];
	for (let tx = Math.floor((x0 - 2) / 256); tx <= Math.floor((x1 + 2) / 256); tx++) for (let ty = Math.floor((y0 - 2) / 256); ty <= Math.floor((y1 + 2) / 256); ty++) jobs.push([tx, ty]);
	console.log(`${jobs.length} elevation tiles, zoom ${z}`);
	while (jobs.length) {
		await Promise.all(jobs.splice(0, 4).map(async ([tx, ty]) => {
			const data = await cached(`tiles/${z}_${tx}_${ty}.png`, async () => {
				const answer = await fetch(`https://s3.amazonaws.com/elevation-tiles-prod/terrarium/${z}/${tx}/${ty}.png`, { headers: { 'User-Agent': AGENT } });
				if (!answer.ok) throw new Error(`Elevation tile ${z}/${tx}/${ty}: ${answer.status}`);
				return Buffer.from(await answer.arrayBuffer());
			});
			tiles.set(`${tx},${ty}`, L.decodePng(data));
		}));
	}
	const pixel = (u, v) => {
		const t = tiles.get(`${Math.floor(u / 256)},${Math.floor(v / 256)}`);
		if (!t) return 0;
		const i = ((v % 256) * t.width + (u % 256)) * t.channels;
		return t.data[i] * 256 + t.data[i + 1] + t.data[i + 2] / 256 - 32768;
	};
	return (x, y) => {
		const [u, v] = at(x, y), a = Math.floor(u - 0.5), b = Math.floor(v - 0.5), s = u - 0.5 - a, t = v - 0.5 - b;
		return L.lerp(L.lerp(pixel(a, b), pixel(a + 1, b), s), L.lerp(pixel(a, b + 1), pixel(a + 1, b + 1), s), t);
	};
}

/** Outer rings of a way or a multipolygon, in degrees. */
function rings(e) {
	const line = (g) => g.filter(Boolean).map((p) => [p.lat, p.lon]);
	const same = (a, b) => a[0] === b[0] && a[1] === b[1];
	if (e.type === 'way') return e.geometry ? [line(e.geometry)] : [];
	const parts = (e.members || []).filter((m) => m.type === 'way' && m.role !== 'inner' && m.geometry).map((m) => line(m.geometry)).filter((p) => p.length > 1);
	const out = [];
	while (parts.length) {
		let ring = parts.pop();
		for (let found = true; found && !same(ring[0], ring[ring.length - 1]); ) {
			found = false;
			for (let i = 0; i < parts.length; i++) {
				const p = parts[i], end = ring[ring.length - 1];
				if (same(p[0], end)) ring = ring.concat(p.slice(1));
				else if (same(p[p.length - 1], end)) ring = ring.concat(p.slice().reverse().slice(1));
				else continue;
				parts.splice(i, 1); found = true; break;
			}
		}
		if (ring.length > 3) out.push(ring);
	}
	return out;
}

/** The part of an outline inside a square: enough for ponds, rivers and fields. */
function cut(p, h) {
	const sides = [(q) => q[0] + h, (q) => h - q[0], (q) => q[1] + h, (q) => h - q[1]];
	for (const side of sides) {
		const out = [];
		for (let i = 0; i < p.length; i++) {
			const a = p[i], b = p[(i + 1) % p.length], da = side(a), db = side(b);
			if (da >= 0) out.push(a);
			if (da >= 0 !== db >= 0) { const t = da / (da - db); out.push([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t]); }
		}
		p = out;
		if (p.length < 3) return null;
	}
	return p;
}

/** Pieces of a line inside a square. */
function cutLine(p, h) {
	const out = [];
	let now = null;
	for (let i = 1; i < p.length; i++) {
		const a = p[i - 1], b = p[i];
		let t0 = 0, t1 = 1;
		for (const [s, d] of [[a[0] + h, b[0] - a[0]], [h - a[0], a[0] - b[0]], [a[1] + h, b[1] - a[1]], [h - a[1], a[1] - b[1]]]) {
			if (Math.abs(d) < 1e-9) { if (s < 0) t1 = -1; } else if (d > 0) t0 = Math.max(t0, -s / d); else t1 = Math.min(t1, -s / d);
		}
		if (t0 >= t1) { now = null; continue; }
		const at = (t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t];
		if (!now || t0 > 0) out.push((now = [at(t0)]));
		now.push(at(t1));
		if (t1 < 1) now = null;
	}
	return out;
}

const ROADS = { motorway: [2, 14], trunk: [2, 12], primary: [2, 10], secondary: [2, 9], tertiary: [1, 7.5], residential: [1, 6], unclassified: [1, 6], living_street: [1, 5], pedestrian: [1, 5], service: [1, 4.5], road: [1, 5], track: [0, 3.5], footway: [0, 2], path: [0, 1.8], steps: [0, 2], cycleway: [0, 2.4], bridleway: [0, 2] };

function kindOf(t) {
	const b = t.building, all = `${b} ${t.amenity || ''} ${t.man_made || ''}`;
	if (/mosque|church|chapel|cathedral|temple|place_of_worship|monastery|minaret/.test(all)) return KIND.religious;
	if (/storage_tank|silo/.test(all)) return KIND.tank;
	if (/industrial|warehouse|hangar|garage|depot|farm_auxiliary|barn|greenhouse|service|power|factory/.test(all)) return KIND.industrial;
	if (/retail|commercial|office|hotel|school|hospital|university|public|civic|government|kindergarten|supermarket|train_station|apartments|dormitory/.test(all) || t.shop || t.tourism || t.office || t.amenity) return KIND.public;
	return KIND.house;
}
function heightOf(t, kind, size, rnd) {
	const tall = parseFloat(t.height), levels = parseFloat(t['building:levels']);
	if (tall > 2 && tall < 120) return tall;
	if (levels >= 1 && levels < 35) return levels * 3.1 + 0.7;
	if (kind === KIND.religious) return 8 + Math.min(size / 80, 5);
	if (kind === KIND.industrial) return size > 250 ? 6 + rnd() * 3 : 3.2 + rnd();
	if (size < 25) return 2.6 + rnd() * 0.5;
	const up = rnd() + (kind === KIND.public ? 0.35 : 0) + (size > 400 ? 0.15 : 0);
	const floors = biome === 'desert' ? (up > 0.92 ? 3 : up > 0.4 ? 2 : 1) : biome === 'jungle' ? (up > 0.62 ? 2 : 1) : up > 0.95 ? 3 : up > 0.3 ? 2 : 1;
	return floors * 3 + 0.6 + rnd() * 0.7;
}

(async () => {
	const data = await mapData();
	console.log(`${data.elements.length} things on the map`);

	// Look for the busiest square
	const cos0 = M_LAT * Math.cos((lat0 * Math.PI) / 180);
	let lat = lat0, lon = lon0;
	if (WANDER) {
		const spots = data.elements.filter((e) => e.tags && e.tags.building && e.bounds).map((e) => [((e.bounds.minlat + e.bounds.maxlat) / 2 - lat0) * M_LAT, ((e.bounds.minlon + e.bounds.maxlon) / 2 - lon0) * cos0]);
		let best = -1, bx = 0, by = 0;
		for (let x = -WANDER; x <= WANDER; x += 50) for (let y = -WANDER; y <= WANDER; y += 50) {
			let score = 0;
			for (const s of spots) {
				const d = Math.max(Math.abs(s[0] - x), Math.abs(s[1] - y));
				if (d < half) score += d < 300 ? 4 : 1;
			}
			if (score > best) { best = score; bx = x; by = y; }
		}
		lat += bx / M_LAT; lon += by / cos0;
		console.log(`Middle moved by ${bx} m north, ${by} m east: ${lat.toFixed(5)}, ${lon.toFixed(5)}`);
	}
	const cos = M_LAT * Math.cos((lat * Math.PI) / 180), local = (p) => [(p[0] - lat) * M_LAT, (p[1] - lon) * cos];

	// The ground
	const fine = await heights(lat, lon, nearHalf + 100, 14), coarse = await heights(lat, lon, L.FAR_HALF + 200, 70);
	const near = L.makeGrid(nearHalf, L.NEAR_STEP, fine), far = L.makeGrid(L.FAR_HALF, L.FAR_STEP, coarse);
	L.blur(near, 45);
	L.blur(far, 120);

	// The sea is on the right of a coastline
	const coast = data.elements.filter((e) => e.type === 'way' && e.tags && e.tags.natural === 'coastline').map((e) => rings(e)[0].map(local));
	let sea = null;
	if (coast.length) {
		const lines = [];
		for (const c of coast) for (let i = 1; i < c.length; i++) lines.push([c[i - 1], c[i]]);
		/** Metres from the coast, positive on land. */
		const shore = (x, y, reach) => {
			let best = 1e9, sum = 0;
			for (const [a, b] of lines) {
				if (Math.min(a[0], b[0]) - x > reach || x - Math.max(a[0], b[0]) > reach || Math.min(a[1], b[1]) - y > reach || y - Math.max(a[1], b[1]) > reach) continue;
				const d = L.toSegment(x, y, a, b), len = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
				// Near a corner two lines are equally near: the one that is more side-on knows better
				const side = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / len;
				if (d < best - 0.01) { best = d; sum = side; } else if (d < best + 0.01 && Math.abs(side) > Math.abs(sum)) sum = side;
			}
			// x is north and y is east: a positive side is right of the line
			return best > 1e8 ? null : sum > 0 ? -best : best;
		};
		for (const [g, reach, slope] of [[near, 700, 0.07], [far, 1500, 0.02]]) {
			for (let i = 0; i < g.n; i++) for (let j = 0; j < g.n; j++) {
				const at = i * g.n + j, d = shore(-g.half + i * g.step, -g.half + j * g.step, reach);
				if (d === null) { if (g.z[at] < 1) g.z[at] = -12; continue; }
				g.z[at] = d < 0 ? Math.max(-12, d * slope * 2) : Math.max(g.z[at] * L.smooth(0, 70, d), Math.min(d * slope, 1.4));
			}
		}
		if (Math.min(...near.z) < -1 || Math.min(...far.z) < -1) sea = 0;
	}
	L.sew(near, far);

	// Middle at height 0
	let zero = 0, count = 0;
	for (let x = -100; x <= 100; x += 20) for (let y = -100; y <= 100; y += 20) { zero += L.sample(near, x, y); count++; }
	zero /= count;
	for (const g of [near, far]) for (let i = 0; i < g.z.length; i++) g.z[i] -= zero;
	if (sea !== null) sea = -zero;
	const wet = (x, y) => sea !== null && L.sample(near, x, y) < sea + 0.15;

	const place = { id, name, biome, real: true, lat: +lat.toFixed(6), lon: +lon.toFixed(6), half, sea, near, far, houses: [], roads: [], water: [], trees: [], cars: [] };
	const cells = near.n - 1;
	place.cover = new Array(cells * cells).fill(COVER.ground);
	const woods = [], taken = new L.Taken(nearHalf);
	const paint = (p, cover) => {
		const b = L.bounds(p);
		for (let i = Math.max(0, Math.floor((b[0] + nearHalf) / 20)); i < Math.min(cells, (b[2] + nearHalf) / 20); i++) for (let j = Math.max(0, Math.floor((b[1] + nearHalf) / 20)); j < Math.min(cells, (b[3] + nearHalf) / 20); j++) {
			if (L.inside(p, -nearHalf + i * 20 + 10, -nearHalf + j * 20 + 10)) place.cover[i * cells + j] = cover;
		}
	};

	for (const e of data.elements) {
		const t = e.tags || {};
		if (e.type === 'node' || t.natural === 'coastline') continue;
		if (t.building) {
			if (t.building === 'no' || t.building === 'roof' || t.location === 'underground') continue;
			for (const ring of rings(e)) {
				const p = L.outline(ring.map(local), 0.7);
				if (!p) continue;
				const size = L.area(p), mx = p.reduce((s, q) => s + q[0], 0) / p.length, my = p.reduce((s, q) => s + q[1], 0) / p.length;
				if (size < 9 || size > 40000 || Math.max(Math.abs(mx), Math.abs(my)) > half || L.sample(near, mx, my) < (sea === null ? -1e9 : sea - 1)) continue;
				const rnd = L.random(L.hash(e.type + e.id)), kind = kindOf(t);
				place.houses.push({ k: kind, h: heightOf(t, kind, size, rnd), p });
				taken.fill(p, 1);
			}
		} else if (t.highway) {
			const c = ROADS[t.highway.replace('_link', '')];
			if (!c || t.area === 'yes' || t.tunnel === 'yes' || !e.geometry) continue;
			const given = parseFloat(t.width), w = given > 1 && given < 25 ? Math.max(given, c[1] * 0.7) : c[1];
			for (const p of cutLine(rings(e)[0].map(local), nearHalf - 2)) {
				const q = L.thin(p, 0.5);
				if (q.length > 1) place.roads.push({ c: c[0], w, p: q });
			}
		} else if (t.waterway && t.waterway !== 'riverbank') {
			// A line: make it a ribbon
			const w = parseFloat(t.width) || { river: 12, canal: 5, stream: 2.2 }[t.waterway];
			if (t.intermittent === 'yes' && biome === 'desert') continue;
			for (const line of cutLine(rings(e)[0].map(local), nearHalf - 10)) {
				const q = L.thin(line, 1.5);
				for (let i = 1; i < q.length; i++) {
					const [a, b] = [q[i - 1], q[i]], len = Math.hypot(b[0] - a[0], b[1] - a[1]);
					if (len < 0.5) continue;
					const u = [((b[0] - a[0]) / len) * w / 2, ((b[1] - a[1]) / len) * w / 2], s = 0.4;
					const o = L.outline([[a[0] - u[0] * s - u[1], a[1] - u[1] * s + u[0]], [a[0] - u[0] * s + u[1], a[1] - u[1] * s - u[0]], [b[0] + u[0] * s + u[1], b[1] + u[1] * s - u[0]], [b[0] + u[0] * s - u[1], b[1] + u[1] * s + u[0]]], 0.1);
					if (o) place.water.push(o);
				}
			}
		} else {
			for (const ring of rings(e)) {
				const inner = cut(ring.map(local), nearHalf - 1), p = inner && L.outline(inner, 1.5, 120);
				if (!p) continue;
				const what = `${t.natural || ''} ${t.landuse || ''} ${t.leisure || ''}`;
				if (/\bwater\b/.test(what) || t.waterway === 'riverbank') { if (t.intermittent !== 'yes' || biome !== 'desert') place.water.push(p); }
				else if (/wood|forest/.test(what)) { paint(p, COVER.forest); woods.push([p, 90]); }
				else if (/scrub|wetland/.test(what)) { paint(p, COVER.grass); woods.push([p, 260]); }
				else if (/orchard|plant_nursery|vineyard/.test(what)) { paint(p, COVER.farm); woods.push([p, 110]); }
				else if (/farm/.test(what)) paint(p, COVER.farm);
				else if (/park|garden|cemetery/.test(what)) { paint(p, COVER.grass); woods.push([p, 220]); }
				else if (/grass|meadow|pitch|recreation|golf/.test(what)) paint(p, COVER.grass);
				else if (/beach|sand/.test(what)) paint(p, COVER.sand);
				else if (/rock|scree/.test(what)) paint(p, COVER.rock);
			}
		}
	}
	for (const r of place.roads) taken.line(r.p, r.w, 2);
	for (const p of place.water) taken.fill(p, 3, 0.5);

	// Yards around houses, sand at the shore
	const near2 = new Uint8Array(cells * cells);
	for (const h of place.houses) for (const q of h.p) {
		const i = Math.floor((q[0] + nearHalf) / 20), j = Math.floor((q[1] + nearHalf) / 20);
		near2[i * cells + j] = 1;
	}
	for (let i = 0; i < cells; i++) for (let j = 0; j < cells; j++) {
		const at = i * cells + j, x = -nearHalf + i * 20 + 10, y = -nearHalf + j * 20 + 10;
		if (near2[at] && place.cover[at] !== COVER.forest) place.cover[at] = COVER.yard;
		if (sea !== null && L.sample(near, x, y) < sea + 0.9) place.cover[at] = COVER.sand;
	}

	// Trees: the real ones, then woods and gardens, then what grows wild here
	const rnd = L.random(L.hash(id));
	const free = (x, y) => Math.max(Math.abs(x), Math.abs(y)) < nearHalf - 3 && !taken.get(x, y) && !wet(x, y);
	const grow = (x, y, kind) => { if (free(x, y)) { place.trees.push([x, y, 0.75 + rnd() * 0.6, kind]); return true; } return false; };
	const usual = () => (biome === 'desert' ? (rnd() < 0.6 ? 1 : 2) : biome === 'jungle' ? (rnd() < 0.3 ? 1 : 0) : biome === 'snow' ? (rnd() < 0.5 ? 3 : 2) : rnd() < 0.4 ? 1 : 0);
	for (const e of data.elements) if (e.type === 'node' && e.lat) { const [x, y] = local([e.lat, e.lon]); grow(x, y, biome === 'desert' ? 1 : 0); }
	const MOST = 9000;
	for (const [p, each] of woods) {
		const b = L.bounds(p), spread = Math.sqrt(each);
		for (let x = b[0]; x < b[2]; x += spread) for (let y = b[1]; y < b[3]; y += spread) {
			const u = x + (rnd() - 0.5) * spread, v = y + (rnd() - 0.5) * spread;
			if (place.trees.length < MOST * 0.7 && L.inside(p, u, v)) grow(u, v, usual());
		}
	}
	const wild = { desert: 900, snow: 700, jungle: 5000, temperate: 2600 }[biome];
	for (let i = 0; i < wild && place.trees.length < MOST; i++) {
		const x = (rnd() * 2 - 1) * nearHalf, y = (rnd() * 2 - 1) * nearHalf, at = Math.floor((x + nearHalf) / 20) * cells + Math.floor((y + nearHalf) / 20);
		const cover = place.cover[at];
		if (cover === COVER.sand && biome !== 'jungle') continue;
		// Few among the houses, many on the hills
		if (cover === COVER.yard && rnd() > 0.5) continue;
		if (cover === COVER.farm && rnd() > 0.25) continue;
		grow(x, y, cover === COVER.sand ? 1 : usual());
	}
	place.cars = L.parkCars(place.roads.filter((r) => !wet(r.p[0][0], r.p[0][1])), taken, half, rnd, 0.05).filter((c) => !wet(c[0], c[1])).slice(0, 450);
	L.write(place);
	let low = 1e9, high = -1e9;
	for (const h of place.houses) for (const q of h.p) { const z = L.sample(near, q[0], q[1]); low = Math.min(low, z); high = Math.max(high, z); }
	console.log(`Houses stand between ${low.toFixed(1)} and ${high.toFixed(1)} m`);
})().catch((e) => { console.error(e); process.exit(1); });
