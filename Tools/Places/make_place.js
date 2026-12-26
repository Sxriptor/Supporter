// Makes Content/Places/outpost.json: an invented refinery with a small village, no internet needed.
// node make_place.js [seed]
'use strict';
const L = require('./lib.js');
const { KIND, COVER } = L;
const seed = Number(process.argv[2] || 7), rnd = L.random(seed), half = 800, nearHalf = 1200;

// Soft noise
const lattice = (i, j) => L.random((Math.imul(i, 73856093) ^ Math.imul(j, 19349663) ^ seed) >>> 0)();
const noise = (x, y) => { const i = Math.floor(x), j = Math.floor(y), s = L.smooth(0, 1, x - i), t = L.smooth(0, 1, y - j); return L.lerp(L.lerp(lattice(i, j), lattice(i, j + 1), t), L.lerp(lattice(i + 1, j), lattice(i + 1, j + 1), t), s) * 2 - 1; };
const ground = (x, y) => {
	const d = Math.max(Math.abs(x) / 1.1, Math.abs(y)), hills = noise(x / 900 + 9, y / 900) * 60 + noise(x / 350, y / 350 + 4) * 16 + L.smooth(2500, 9000, Math.hypot(x, y)) * (180 + noise(x / 2600, y / 2600) * 170);
	return hills * L.smooth(420, 1100, d) + noise(x / 160, y / 160) * 1.2;
};
const near = L.makeGrid(nearHalf, L.NEAR_STEP, ground), far = L.makeGrid(L.FAR_HALF, L.FAR_STEP, ground);
L.sew(near, far);
const cells = near.n - 1, cover = new Array(cells * cells).fill(COVER.ground);
const place = { id: 'outpost', name: 'Outpost Kestrel', biome: 'temperate', real: false, lat: 0, lon: 0, half, sea: null, near, far, cover, houses: [], roads: [], water: [], trees: [], cars: [] };

const taken = new L.Taken(nearHalf);
const road = (c, w, ...p) => { place.roads.push({ c, w, p }); taken.line(p, w, 2); };
const box = (k, h, x, y, a, b, turn = 0) => {
	const c = Math.cos(turn), s = Math.sin(turn), p = [[-a / 2, -b / 2], [a / 2, -b / 2], [a / 2, b / 2], [-a / 2, b / 2]].map(([u, v]) => [x + u * c - v * s, y + u * s + v * c]);
	place.houses.push({ k, h, p }); taken.fill(p, 1);
};
const tank = (x, y, r, h) => { const p = []; for (let i = 0; i < 12; i++) p.push([x + r * Math.cos((i * Math.PI) / 6), y + r * Math.sin((i * Math.PI) / 6)]); place.houses.push({ k: KIND.tank, h, p }); taken.fill(p, 1); };

// Streets of the compound: x -320 to 320, y -280 to 280
const X = [-300, -180, -60, 60, 180, 300], Y = [-260, -130, 0, 130, 260];
for (const x of X) road(1, 8, [x, Y[0]], [x, Y[4]]);
for (const y of Y) if (y) road(1, 8, [X[0], y], [X[5], y]);
road(2, 10, [-nearHalf + 5, -40], [-800, 10], [-500, 0], [500, 0], [800, 60], [nearHalf - 5, 40]);
road(1, 7, [0, -nearHalf + 5], [30, -700], [0, -260]);
road(1, 7, [0, 260], [-30, 600], [40, nearHalf - 5]);

// Wall with four gates
for (const [ax, ay, bx, by] of [[-325, -285, 325, -285], [-325, 285, 325, 285], [-325, -285, -325, 285], [325, -285, 325, 285]]) {
	const len = Math.hypot(bx - ax, by - ay), n = Math.round(len / 25), turn = Math.atan2(by - ay, bx - ax);
	for (let i = 0; i < n; i++) {
		const t = (i + 0.5) / n, x = L.lerp(ax, bx, t), y = L.lerp(ay, by, t);
		if (Math.abs(ax === bx ? y : x) < 14) continue;
		box(KIND.wall, 3, x, y, len / n - 0.05, 0.8, turn);
	}
}
for (const x of [-318, 318]) for (const y of [-278, 278]) box(KIND.public, 9, x, y, 6, 6);
for (const s of [-1, 1]) { box(KIND.house, 3.2, s * 332, 14, 5, 5); box(KIND.house, 3.2, 14, s * 292, 5, 5); }

// Blocks
const blocks = [];
for (let i = 0; i < 5; i++) for (let j = 0; j < 4; j++) blocks.push([(X[i] + X[i + 1]) / 2, (Y[j] + Y[j + 1]) / 2]);
for (const [x, y] of blocks) {
	const what = rnd();
	if (x === 0) {
		if (Math.abs(y) < 100) { for (const s of [-1, 1]) box(KIND.public, 7 + rnd() * 6, x + s * 27, y, 30, 60 + rnd() * 20); }
		else { box(KIND.industrial, 14, x - 25, y, 34, 34); for (let k = 0; k < 4; k++) tank(x + 22, y - 36 + k * 24, 4, 16 + rnd() * 12); }
	} else if (what < 0.38) for (const [u, v] of [[-26, -28], [26, -28], [-26, 28], [26, 28]]) tank(x + u, y + v, 15 + rnd() * 6, 9 + rnd() * 6);
	else if (what < 0.8) for (const s of [-1, 1]) box(KIND.industrial, 8 + rnd() * 4, x + s * 27, y, 36, 70 + rnd() * 25);
	else for (let i = 0; i < 5; i++) for (let j = 0; j < 5; j++) if (rnd() < 0.7) box(KIND.container, rnd() < 0.4 ? 5.2 : 2.6, x - 36 + i * 18, y - 40 + j * 20, 6.1, 2.5, rnd() < 0.3 ? Math.PI / 2 : 0);
}
for (let i = 0; i < 90; i++) { const x = (rnd() * 2 - 1) * 300, y = (rnd() * 2 - 1) * 260; if ([[0, 0], [6, 0], [-6, 0], [0, 6], [0, -6]].every(([u, v]) => !taken.get(x + u, y + v))) box(KIND.container, 2.6, x, y, 6.1, 2.5, Math.floor(rnd() * 4) * 0.785); }

// Villages on the way in
for (const [line, count] of [[[[-790, 8], [-420, 0]], 34], [[[420, 0], [790, 56]], 34], [[[28, -690], [2, -330]], 26], [[[-4, 330], [-28, 590]], 22]]) {
	const [a, b] = line, turn = Math.atan2(b[1] - a[1], b[0] - a[0]);
	for (let i = 0; i < count; i++) {
		const t = rnd(), side = (rnd() < 0.5 ? -1 : 1) * (17 + Math.floor(rnd() * 3) * 24), x = L.lerp(a[0], b[0], t) - Math.sin(turn) * side, y = L.lerp(a[1], b[1], t) + Math.cos(turn) * side;
		let ok = true;
		for (let u = -10; u <= 10; u += 2) for (let v = -10; v <= 10; v += 2) if (taken.get(x + u, y + v)) ok = false;
		if (ok) box(KIND.house, 3.4 + (rnd() < 0.4 ? 3 : 0) + rnd(), x, y, 9 + rnd() * 4, 7 + rnd() * 3, turn + (rnd() < 0.5 ? 0 : Math.PI / 2));
	}
}

for (let i = 0; i < cells; i++) for (let j = 0; j < cells; j++) {
	const x = -nearHalf + i * 20 + 10, y = -nearHalf + j * 20 + 10;
	cover[i * cells + j] = Math.abs(x) < 325 && Math.abs(y) < 285 ? COVER.yard : noise(x / 220 + 50, y / 220) > 0.02 ? COVER.forest : noise(x / 300, y / 300 + 70) > 0.25 ? COVER.farm : COVER.grass;
}
for (let i = 0; i < 16000 && place.trees.length < 7000; i++) {
	const x = (rnd() * 2 - 1) * (nearHalf - 5), y = (rnd() * 2 - 1) * (nearHalf - 5), c = cover[Math.floor((x + nearHalf) / 20) * cells + Math.floor((y + nearHalf) / 20)];
	if (taken.get(x, y) || c === COVER.yard || (c !== COVER.forest && rnd() > (c === COVER.farm ? 0.03 : 0.12))) continue;
	place.trees.push([x, y, 0.75 + rnd() * 0.6, rnd() < 0.55 ? 1 : rnd() < 0.8 ? 0 : 2]);
}
place.cars = L.parkCars(place.roads, taken, half, rnd, 0.09).slice(0, 200);
L.write(place);
