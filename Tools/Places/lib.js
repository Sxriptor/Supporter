// Shared by fetch_place.js and make_place.js. No dependencies.
// Metres, x = north, y = east, middle at 0,0. File numbers: outlines and points in decimetres, heights in centimetres.
'use strict';
const fs = require('fs'), path = require('path'), zlib = require('zlib');

const ROOT = path.resolve(__dirname, '..', '..');
const PLACES = path.join(ROOT, 'Content', 'Places');
const CREDIT = 'Map data (c) OpenStreetMap contributors';
const NEAR_STEP = 20, FAR_STEP = 200, FAR_HALF = 9600;
const KIND = { house: 0, industrial: 1, public: 2, religious: 3, tank: 4, wall: 5, container: 6 };
const COVER = { ground: 0, grass: 1, forest: 2, farm: 3, sand: 4, rock: 5, yard: 6 };

function random(seed) {
	let a = seed >>> 0;
	return () => {
		a = (a + 0x6d2b79f5) >>> 0;
		let t = Math.imul(a ^ (a >>> 15), 1 | a);
		t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
		return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
	};
}
function hash(text) {
	let h = 2166136261;
	for (const c of String(text)) h = Math.imul(h ^ c.charCodeAt(0), 16777619);
	return h >>> 0;
}
const lerp = (a, b, t) => a + (b - a) * t;
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
const smooth = (a, b, v) => { const t = clamp((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); };

/** PNG to {width, height, rgb(x,y)}: 8 bit colour without interlace is all the tiles use. */
function decodePng(buffer) {
	let at = 8, width = 0, height = 0, channels = 3;
	const parts = [];
	while (at < buffer.length) {
		const size = buffer.readUInt32BE(at), type = buffer.toString('ascii', at + 4, at + 8), body = buffer.subarray(at + 8, at + 8 + size);
		if (type === 'IHDR') {
			width = body.readUInt32BE(0); height = body.readUInt32BE(4);
			channels = { 2: 3, 6: 4 }[body[9]];
			if (body[8] !== 8 || !channels || body[12]) throw new Error('Unexpected PNG format');
		} else if (type === 'IDAT') parts.push(body);
		at += size + 12;
	}
	const raw = zlib.inflateSync(Buffer.concat(parts)), stride = width * channels, out = Buffer.alloc(stride * height);
	for (let y = 0; y < height; y++) {
		const filter = raw[y * (stride + 1)];
		for (let x = 0; x < stride; x++) {
			const v = raw[y * (stride + 1) + 1 + x];
			const a = x >= channels ? out[y * stride + x - channels] : 0, b = y ? out[(y - 1) * stride + x] : 0;
			const c = x >= channels && y ? out[(y - 1) * stride + x - channels] : 0;
			let add = 0;
			if (filter === 1) add = a;
			else if (filter === 2) add = b;
			else if (filter === 3) add = (a + b) >> 1;
			else if (filter === 4) {
				const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
				add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
			}
			out[y * stride + x] = (v + add) & 255;
		}
	}
	return { width, height, channels, data: out };
}

/** Square grid of heights. z[row * n + col], row goes north, col goes east. */
function makeGrid(half, step, height) {
	const n = Math.round((2 * half) / step) + 1, z = new Float64Array(n * n);
	for (let i = 0; i < n; i++) for (let j = 0; j < n; j++) z[i * n + j] = height(-half + i * step, -half + j * step);
	return { half, step, n, z };
}
function sample(g, x, y) {
	const u = clamp((x + g.half) / g.step, 0, g.n - 1.000001), v = clamp((y + g.half) / g.step, 0, g.n - 1.000001);
	const i = Math.floor(u), j = Math.floor(v), a = u - i, b = v - j, at = i * g.n + j;
	return lerp(lerp(g.z[at], g.z[at + 1], b), lerp(g.z[at + g.n], g.z[at + g.n + 1], b), a);
}
function blur(g, sigma) {
	const reach = Math.ceil((sigma * 2.5) / g.step), k = [];
	if (reach < 1) return;
	for (let i = -reach; i <= reach; i++) k.push(Math.exp(-0.5 * ((i * g.step) / sigma) ** 2));
	for (const along of [1, g.n]) {
		const src = g.z.slice();
		for (let i = 0; i < g.n; i++) for (let j = 0; j < g.n; j++) {
			let sum = 0, w = 0;
			for (let d = -reach; d <= reach; d++) {
				const ii = along === 1 ? i : i + d, jj = along === 1 ? j + d : j;
				if (ii < 0 || jj < 0 || ii >= g.n || jj >= g.n) continue;
				sum += src[ii * g.n + jj] * k[d + reach]; w += k[d + reach];
			}
			g.z[i * g.n + j] = sum / w;
		}
	}
}
/** The fine grid turns into the coarse one at its rim, so there is no gap between them. */
function sew(near, far, width = 200) {
	for (let i = 0; i < near.n; i++) for (let j = 0; j < near.n; j++) {
		const x = -near.half + i * near.step, y = -near.half + j * near.step;
		const t = smooth(near.half - width, near.half, Math.max(Math.abs(x), Math.abs(y)));
		if (t > 0) near.z[i * near.n + j] = lerp(near.z[i * near.n + j], sample(far, x, y), t);
	}
}

function area(p) {
	let sum = 0;
	for (let i = 0; i < p.length; i++) { const a = p[i], b = p[(i + 1) % p.length]; sum += a[0] * b[1] - b[0] * a[1]; }
	return sum / 2;
}
function inside(p, x, y) {
	let odd = false;
	for (let i = 0, j = p.length - 1; i < p.length; j = i++) {
		const a = p[i], b = p[j];
		if (a[1] > y !== b[1] > y && x < ((b[0] - a[0]) * (y - a[1])) / (b[1] - a[1]) + a[0]) odd = !odd;
	}
	return odd;
}
function bounds(p) {
	const b = [1e9, 1e9, -1e9, -1e9];
	for (const [x, y] of p) { b[0] = Math.min(b[0], x); b[1] = Math.min(b[1], y); b[2] = Math.max(b[2], x); b[3] = Math.max(b[3], y); }
	return b;
}
function toSegment(x, y, a, b) {
	const dx = b[0] - a[0], dy = b[1] - a[1], l = dx * dx + dy * dy;
	const t = l ? clamp(((x - a[0]) * dx + (y - a[1]) * dy) / l, 0, 1) : 0;
	return Math.hypot(x - a[0] - dx * t, y - a[1] - dy * t);
}
function thin(points, tolerance) {
	if (points.length < 3) return points;
	let far = 0, at = 0;
	const a = points[0], b = points[points.length - 1];
	for (let i = 1; i < points.length - 1; i++) { const d = toSegment(points[i][0], points[i][1], a, b); if (d > far) { far = d; at = i; } }
	if (far <= tolerance) return [a, b];
	return thin(points.slice(0, at + 1), tolerance).slice(0, -1).concat(thin(points.slice(at), tolerance));
}
/** Closed outline: no repeated last point, few corners, counter-clockwise in x,y. Null if nothing is left. */
function outline(points, tolerance, most = 16) {
	let p = points.slice();
	const same = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]) < 0.3;
	if (p.length > 1 && same(p[0], p[p.length - 1])) p.pop();
	if (p.length < 3) return null;
	// Start at the corner farthest from the middle, that one always stays
	const mx = p.reduce((s, q) => s + q[0], 0) / p.length, my = p.reduce((s, q) => s + q[1], 0) / p.length;
	let start = 0;
	p.forEach((q, i) => { if (Math.hypot(q[0] - mx, q[1] - my) > Math.hypot(p[start][0] - mx, p[start][1] - my)) start = i; });
	p = p.slice(start).concat(p.slice(0, start));
	let out;
	do {
		let half = 0;
		p.forEach((q, i) => { if (Math.hypot(q[0] - p[0][0], q[1] - p[0][1]) > Math.hypot(p[half][0] - p[0][0], p[half][1] - p[0][1])) half = i; });
		if (!half) return null;
		out = thin(p.slice(0, half + 1), tolerance).slice(0, -1).concat(thin(p.slice(half).concat([p[0]]), tolerance).slice(0, -1));
		tolerance *= 1.5;
	} while (out.length > most);
	if (out.length < 3 || Math.abs(area(out)) < 1) return null;
	return area(out) < 0 ? out.reverse() : out;
}

const dm = (v) => Math.round(v * 10);
const flat = (points) => points.flatMap((p) => [dm(p[0]), dm(p[1])]);
const grid = (g) => ({ half: g.half, step: g.step, n: g.n, z: Array.from(g.z, (v) => Math.round(v * 100)) });

/**
 * near.cover: one digit for each cell. house: {k kind, h height m, p outline}. road: {c class 0 path 1 street 2 main, w width, p}.
 * tree: [x, y, size, kind]: 0 the usual one here, 1 palm or fir, 2 bush, 3 rock. car: [x, y, degrees, model 0 to 3].
 */
function write(place) {
	const file = {
		id: place.id, name: place.name, biome: place.biome, real: place.real, attribution: place.real ? CREDIT : 'Invented place. Other places: ' + CREDIT,
		lat: place.lat, lon: place.lon, half: place.half, sea: place.sea === null || place.sea === undefined ? null : Math.round(place.sea * 100),
		near: { ...grid(place.near), cover: place.cover.join('') }, far: grid(place.far),
		houses: place.houses.map((h) => [h.k, dm(h.h), ...flat(h.p)]),
		roads: place.roads.map((r) => [r.c, dm(r.w), ...flat(r.p)]),
		water: place.water.map(flat),
		trees: place.trees.flatMap((t) => [dm(t[0]), dm(t[1]), Math.round(t[2] * 100), t[3]]),
		cars: place.cars.flatMap((c) => [dm(c[0]), dm(c[1]), Math.round(c[2]), c[3]]),
	};
	fs.mkdirSync(PLACES, { recursive: true });
	const target = path.join(PLACES, place.id + '.json');
	fs.writeFileSync(target, JSON.stringify(file));
	const index = path.join(PLACES, 'index.json');
	let list = [];
	try { list = JSON.parse(fs.readFileSync(index, 'utf8')); } catch { /* first one */ }
	const entry = { id: place.id, name: place.name, biome: place.biome, real: place.real, attribution: file.attribution };
	const old = list.findIndex((e) => e.id === place.id);
	if (old >= 0) list[old] = entry; else list.push(entry);
	list.sort((a, b) => Number(b.real) - Number(a.real));
	fs.writeFileSync(index, JSON.stringify(list, null, '\t') + '\n');
	console.log(`${target}: ${(fs.statSync(target).size / 1024).toFixed(0)} KB, ${file.houses.length} houses, ${file.roads.length} roads, ${file.water.length} waters, ${file.trees.length / 4} trees, ${file.cars.length / 4} cars, sea ${file.sea}`);
}

/** What stands where, on a 2 m grid: keeps trees and cars out of houses and roads. */
class Taken {
	constructor(half) { this.half = half; this.n = Math.ceil(half); this.map = new Uint8Array(this.n * this.n); }
	at(x, y) { const i = Math.floor((x + this.half) / 2), j = Math.floor((y + this.half) / 2); return i < 0 || j < 0 || i >= this.n || j >= this.n ? -1 : i * this.n + j; }
	get(x, y) { const i = this.at(x, y); return i < 0 ? 0 : this.map[i]; }
	fill(p, value, grow = 1) {
		const b = bounds(p);
		for (let x = b[0] - grow; x <= b[2] + grow; x += 1.5) for (let y = b[1] - grow; y <= b[3] + grow; y += 1.5) {
			const i = this.at(x, y);
			if (i >= 0 && (inside(p, x, y) || p.some((a, k) => toSegment(x, y, a, p[(k + 1) % p.length]) < grow))) this.map[i] = value;
		}
	}
	line(p, width, value) {
		for (let k = 1; k < p.length; k++) {
			const a = p[k - 1], b = p[k], len = Math.hypot(b[0] - a[0], b[1] - a[1]), w = width / 2 + 0.5;
			for (let d = 0; d <= len; d += 1.5) for (let s = -w; s <= w; s += 1.5) {
				const t = len ? d / len : 0, i = this.at(a[0] + (b[0] - a[0]) * t - ((b[1] - a[1]) / (len || 1)) * s, a[1] + (b[1] - a[1]) * t + ((b[0] - a[0]) / (len || 1)) * s);
				if (i >= 0 && !this.map[i]) this.map[i] = value;
			}
		}
	}
}

/** Parked cars along the streets. */
function parkCars(roads, taken, half, rnd, chance) {
	const cars = [];
	for (const r of roads) {
		if (r.c === 0) continue;
		for (let k = 1; k < r.p.length; k++) {
			const a = r.p[k - 1], b = r.p[k], len = Math.hypot(b[0] - a[0], b[1] - a[1]);
			for (let d = 6; d < len - 6; d += 9) {
				if (rnd() > chance) continue;
				const side = rnd() < 0.5 ? -1 : 1, off = side * (r.w / 2 + 0.6), ux = (b[0] - a[0]) / len, uy = (b[1] - a[1]) / len;
				const x = a[0] + ux * d - uy * off, y = a[1] + uy * d + ux * off;
				if (Math.max(Math.abs(x), Math.abs(y)) > half || taken.get(x, y) === 1 || taken.get(x + ux * 2, y + uy * 2) === 1 || taken.get(x - ux * 2, y - uy * 2) === 1) continue;
				if (cars.some((c) => Math.hypot(c[0] - x, c[1] - y) < 6)) continue;
				cars.push([x, y, (Math.atan2(uy, ux) * 180) / Math.PI + (side < 0 ? 180 : 0) + (rnd() - 0.5) * 8, Math.floor(rnd() * 4)]);
			}
		}
	}
	return cars;
}

module.exports = { fs, path, ROOT, PLACES, CREDIT, NEAR_STEP, FAR_STEP, FAR_HALF, KIND, COVER, random, hash, lerp, clamp, smooth, decodePng, makeGrid, sample, blur, sew, area, inside, bounds, toSegment, thin, outline, write, Taken, parkCars };
