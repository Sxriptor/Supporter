// Guns, blasts, the plane, warnings and buttons. All made here from noise and sines.
'use strict';
const S = require('./lib');
const { sec, buf, lerp, smooth, curve, apply, fill, lp, hp, bp, white, pink, mix, sweep, modal, edges, room, drive, save, TAU } = S;
const E = Math.exp;
const { sin, PI } = Math;
/** Rises once in `a` seconds, then dies away. */
const hit = (a, tau) => t => (t < a ? sin(PI / 2 * t / a) : E(-(t - a) / tau));
/** A burst of filtered noise. */
const puff = (r, type, f, q, a, tau) => edges(apply(S[type](white(sec(a + tau * 7), r), f, q), hit(a, tau)), 0.0002, tau);
/** A low thump that falls from hi to lo hertz. */
const boom = (hi, lo, fall, tau) => sweep(tau * 6, t => lo + (hi - lo) * E(-t / fall), hit(0.003, tau));
/** Steel on steel. */
const clank = (r, f, ring) => modal(f, [1, 1.53, 2.31, 2.97, 4.12, 5.43].map((m, i) => [m * r.range(0.97, 1.03), 0.7 / (1 + i * 0.5), ring / (1 + i * 0.7)]), ring * 5, r);
/** Bits that fall and roll: rate(t) a second. */
function bits(length, r, rate, make) {
	const o = buf(length);
	for (let t = 0; t < length;) { t += -Math.log(1 - r() * 0.999) / Math.max(0.5, rate(t)); if (t < length) mix(o, make(t), t, 0.15 + 0.85 * r() ** 3); }
	return o;
}
/** An explosion from far away: no snap, a slow body, a long roll over the hills. */
function far(seed, { length, low, tau, cut, roll, crack }) {
	const r = S.rng(seed), n = sec(length), o = buf(length), w = S.wander(length, 9, r);
	mix(o, boom(low * 2.4, low, 0.05, tau), 0, 1.5);
	mix(o, apply(lp(pink(n, r), t => 120 + cut * E(-t / (tau * 0.8)), 0.8), hit(0.008, tau * 0.9)), 0, 3);
	mix(o, puff(r, 'bp', cut * 1.6, 0.8, 0.002, 0.03), 0, crack);
	mix(o, apply(lp(pink(n, r), 230, 0.8), t => smooth(0.05, 0.3, t) * E(-t / (length * 0.27)) * (0.35 + 0.65 * w(t))), 0, roll);
	return o;
}

const guns = {
	// 50 rounds in 2 seconds, so 25 a second. The barrels hum in between.
	gun25_loop() {
		const r = S.rng(1), len = 2, n = sec(len), o = buf(len);
		for (let i = 0; i < 50; i++) {
			const g = r.range(0.88, 1);
			mix(o, boom(190, 74, 0.008, 0.017), i / 25, 1.2 * g, true);
			mix(o, puff(r, 'lp', 1500 * r.range(0.9, 1.1), 0.8, 0.0008, 0.0085), i / 25, 1.1 * g, true);
			mix(o, puff(r, 'bp', 2700, 0.9, 0.0004, 0.004), i / 25 + 0.012, 0.22 * g, true);
		}
		mix(o, fill(n, t => sin(TAU * 200 * t) * 0.05 + sin(TAU * 400 * t) * 0.03));
		mix(o, bp(pink(n, r, true), 480, 1, true), 0, 0.3);
		save('gun25_loop', room(o, 0.12, { wrap: true, size: 0.55, low: 90 }), { loop: true, squeeze: 1.8 });
	},
	// The last round, its echo in the cabin, barrels running down
	gun25_tail() {
		const r = S.rng(2), len = 1.1, o = buf(len);
		mix(o, boom(190, 70, 0.01, 0.035), 0, 1.2); mix(o, puff(r, 'lp', 1400, 0.8, 0.0008, 0.02), 0, 1.1);
		mix(o, sweep(len, t => 90 + 330 * E(-t / 0.5), t => smooth(0, 0.05, t) * E(-t / 0.3)), 0, 0.1);
		mix(o, bits(0.5, r, t => 26 * (1 - t), () => clank(r, r.range(1700, 3000), 0.02)), 0.08, 0.12);
		save('gun25_tail', room(o, 0.35, { size: 0.72, tail: 0.3, low: 80 }), { fadeOut: 0.4, squeeze: 1.4 });
	},
	gun40() {
		const r = S.rng(3), o = buf(1.1);
		mix(o, boom(150, 52, 0.022, 0.1), 0, 1.5); mix(o, puff(r, 'lp', 1100, 0.8, 0.001, 0.035), 0, 1.5);
		mix(o, puff(r, 'bp', 2300, 0.8, 0.0005, 0.007), 0, 0.5);
		mix(o, clank(r, 410, 0.05), 0.11, 0.24); mix(o, clank(r, 690, 0.04), 0.2, 0.16);
		save('gun40', room(o, 0.22, { size: 0.68, tail: 0.3, low: 70 }), { fadeOut: 0.35, squeeze: 2 });
	},
	// Felt through the floor more than heard, then the breech slams back and everything loose rattles
	gun105() {
		const r = S.rng(4), len = 3, n = sec(len), o = buf(len), w = S.wander(len, 13, r);
		mix(o, boom(105, 31, 0.06, 0.38), 0, 1.7); mix(o, boom(210, 58, 0.03, 0.12), 0, 0.9);
		mix(o, puff(r, 'lp', 700, 0.8, 0.002, 0.11), 0, 1.8); mix(o, puff(r, 'bp', 1700, 0.7, 0.0006, 0.012), 0, 0.5);
		mix(o, apply(lp(pink(n, r), 170, 0.9), t => smooth(0.02, 0.15, t) * E(-t / 0.7) * (0.5 + 0.5 * w(t))), 0, 2);
		mix(o, bits(1.1, r, t => 45 * E(-t / 0.4), () => clank(r, r.range(900, 2600), 0.018)), 0.06, 0.1);
		mix(o, clank(r, 235, 0.14), 0.34, 0.42); mix(o, puff(r, 'bp', 900, 1, 0.001, 0.03), 0.34, 0.35); mix(o, clank(r, 330, 0.1), 0.47, 0.22);
		save('gun105', room(o, 0.25, { size: 0.78, tail: 0.3, low: 60 }), { fadeOut: 0.6, squeeze: 2.2, lowCut: 22 });
	},
	// Breech opens, case out, shell in, breech shut
	reload_105() {
		const r = S.rng(5), len = 3.2, o = buf(len);
		mix(o, clank(r, 300, 0.09), 0.05, 0.7); mix(o, puff(r, 'bp', 1200, 1, 0.002, 0.03), 0.05, 0.5);
		mix(o, apply(bp(pink(sec(0.5), r), t => 900 + 500 * t, 1.5), t => sin(PI * t / 0.5) ** 2), 0.25, 0.8);
		mix(o, clank(r, 820, 0.35), 0.72, 0.6); mix(o, clank(r, 860, 0.2), 0.95, 0.25); mix(o, clank(r, 845, 0.12), 1.08, 0.12);
		mix(o, apply(bp(pink(sec(0.75), r), t => 420 + 700 * t, 1.3), t => smooth(0, 0.3, t) * (1 - smooth(0.6, 0.75, t))), 1.5, 1.2);
		mix(o, boom(130, 70, 0.02, 0.05), 2.22, 0.9);
		mix(o, clank(r, 245, 0.13), 2.5, 1); mix(o, boom(160, 62, 0.02, 0.07), 2.5, 1.1); mix(o, puff(r, 'bp', 1500, 0.9, 0.0008, 0.02), 2.5, 0.7); mix(o, clank(r, 520, 0.06), 2.63, 0.4);
		save('reload_105', room(o, 0.2, { size: 0.66, tail: 0.01 }), { fadeOut: 0.3, squeeze: 1.4 });
	},
	clip_40() {
		const r = S.rng(6), o = buf(0.8);
		mix(o, apply(bp(pink(sec(0.18), r), 1500, 1.2), t => sin(PI * t / 0.18)), 0, 0.7);
		mix(o, clank(r, 520, 0.06), 0.17, 0.8); mix(o, puff(r, 'bp', 1800, 1, 0.0006, 0.012), 0.17, 0.7); mix(o, boom(170, 90, 0.01, 0.03), 0.17, 0.6);
		mix(o, clank(r, 740, 0.04), 0.4, 0.6); mix(o, puff(r, 'bp', 2400, 1, 0.0006, 0.009), 0.4, 0.5);
		save('clip_40', room(o, 0.15, { size: 0.6, tail: 0.15 }), { fadeOut: 0.15, squeeze: 1.3 });
	}
};

const ground = {
	blast_25() { save('blast_25', far(10, { length: 0.9, low: 68, tau: 0.055, cut: 900, roll: 0.5, crack: 0.5 }), { fadeOut: 0.3, squeeze: 1.4 }); },
	blast_40() { save('blast_40', far(11, { length: 2, low: 50, tau: 0.16, cut: 750, roll: 1.4, crack: 0.45 }), { fadeOut: 0.6, squeeze: 1.7 }); },
	blast_105() { save('blast_105', far(12, { length: 4.5, low: 33, tau: 0.48, cut: 620, roll: 2.6, crack: 0.4 }), { fadeOut: 1.4, squeeze: 2.2, lowCut: 22 }); },
	collapse() {
		const r = S.rng(13), len = 4, n = sec(len), o = buf(len), w = S.wander(len, 11, r);
		const push = t => smooth(0, 0.5, t) * (1 - smooth(1.6, 4, t));
		mix(o, apply(lp(pink(n, r), 150, 0.9), t => push(t) * (0.5 + 0.5 * w(t))), 0, 3);
		mix(o, apply(bp(pink(n, r), t => 520 - 80 * t, 0.7), t => push(t) * (0.3 + 0.7 * w(t + 1))), 0, 1.5);
		mix(o, bits(3, r, t => 30 * push(t) + 2, () => S.knock(r.range(130, 520), r.range(0.1, 0.25), r)), 0.1, 0.55);
		mix(o, boom(90, 40, 0.05, 0.2), 0.75, 1.1); mix(o, boom(80, 36, 0.05, 0.25), 1.3, 0.9);
		save('collapse', lp(o, 1700, 0.7), { fadeIn: 0.03, fadeOut: 1.2, squeeze: 1.6 });
	},
	crack_far() {
		const r = S.rng(14), o = buf(0.7);
		mix(o, puff(r, 'bp', 1300, 0.7, 0.0008, 0.011), 0, 1.4); mix(o, boom(240, 120, 0.01, 0.022), 0.002, 0.5);
		mix(o, puff(r, 'bp', 760, 0.8, 0.006, 0.06), 0.05, 0.35); mix(o, puff(r, 'bp', 540, 0.8, 0.02, 0.09), 0.16, 0.22);
		save('crack_far', o, { fadeOut: 0.25 });
	}
};

const plane = {
	// Four propellers that never quite agree, so the drone beats slowly. All pitches fit the 12 seconds exactly.
	plane_loop() {
		const r = S.rng(20), len = 12, n = sec(len);
		const side = pan => {
			const o = buf(len);
			[[816, 1], [819, 0.8], [813, 0.8], [821, 0.6]].forEach(([turns, g], e) => {
				const f = turns / len, near = pan ? (e % 2 ? 1 : 0.65) : (e % 2 ? 0.65 : 1), ph = r();
				[1, 0.62, 0.34, 0.2, 0.13, 0.08, 0.05].forEach((h, k) => { for (let i = 0; i < n; i++) o[i] += sin(TAU * (f * (k + 1) * i / SR() + ph * (k + 1))) * h * g * near * 0.32; });
			});
			for (const [turns, g] of [[13440, 0.012], [13476, 0.01], [6204, 0.02]]) for (let i = 0; i < n; i++) o[i] += sin(TAU * turns * i / n) * g;
			mix(o, lp(pink(n, r, true), 260, 0.7, true), 0, 1.5); mix(o, bp(pink(n, r, true), 900, 0.5, true), 0, 0.35);
			const slow = S.wander(len, 0.5, r); return apply(o, t => 0.88 + 0.12 * slow(t));
		};
		save('plane_loop', [side(0), side(1)], { loop: true, squeeze: 1.1, lowCut: 30 });
	},
	wind_loop() {
		const r = S.rng(21), len = 10, n = sec(len);
		const side = () => {
			const a = S.wander(len, 0.6, r), b = S.wander(len, 1.7, r), o = buf(len);
			mix(o, bp(pink(n, r, true), t => 420 + 260 * a(t), 0.7, true), 0, 1.6); mix(o, lp(pink(n, r, true), 180, 0.7, true), 0, 1);
			mix(o, apply(bp(white(n, r), t => 1500 + 700 * a(t), 1, true), t => 0.03 + 0.05 * b(t)), 0, 1);
			return apply(o, t => 0.7 + 0.3 * b(t));
		};
		save('wind_loop', [side(), side()], { loop: true });
	},
	missile_whoosh() {
		const r = S.rng(22), len = 3, n = sec(len), o = buf(len), w = S.wander(len, 30, r);
		const near = t => (t < 2.2 ? 0.06 + 0.94 * (t / 2.2) ** 3 : E(-(t - 2.2) / 0.16));
		mix(o, bp(pink(n, r), t => curve([[0, 420], [2, 1000], [2.2, 900], [2.5, 380], [3, 260]], t), 0.7), 0, 2.4);
		mix(o, apply(lp(pink(n, r), 200, 0.8), t => 0.5 + 0.5 * w(t)), 0, 2); mix(o, hp(white(n, r), 3000), 0, 0.12);
		save('missile_whoosh', apply(o, near), { fadeIn: 0.05, fadeOut: 0.2, squeeze: 1.5 });
	},
	// Eight beeps a second, two tones
	warning_loop() {
		const o = buf(1);
		for (let i = 0; i < 8; i++) {
			const f = i % 2 ? 1180 : 1480;
			mix(o, edges(fill(sec(0.075), t => sin(TAU * f * t) + 0.3 * sin(TAU * 3 * f * t)), 0.003, 0.006), i / 8 + 0.01);
		}
		save('warning_loop', o, { loop: true });
	},
	flares() {
		const r = S.rng(24), len = 1.9, o = buf(len);
		for (let i = 0; i < 6; i++) {
			const at = i * 0.13;
			mix(o, boom(230, 95, 0.012, 0.03), at, 0.9); mix(o, puff(r, 'bp', 1300, 0.7, 0.001, 0.018), at, 0.9);
			mix(o, apply(hp(white(sec(0.9), r), 2200), t => smooth(0, 0.05, t) * E(-t / 0.2)), at, 0.16);
		}
		save('flares', room(o, 0.15, { tail: 0.2 }), { fadeOut: 0.4, squeeze: 1.4 });
	},
	plane_hit() {
		const r = S.rng(25), len = 3, n = sec(len), o = buf(len), w = S.wander(len, 16, r);
		mix(o, boom(170, 38, 0.05, 0.3), 0, 1.6); mix(o, puff(r, 'lp', 2600, 0.7, 0.0008, 0.09), 0, 1.6);
		mix(o, clank(r, 170, 0.3), 0.01, 0.5); mix(o, clank(r, 420, 0.2), 0.05, 0.35);
		mix(o, bits(2, r, t => 50 * E(-t / 0.6), () => clank(r, r.range(600, 2800), 0.03)), 0.08, 0.3);
		mix(o, apply(bp(pink(n, r), 160, 0.8), t => smooth(0.05, 0.3, t) * E(-t / 0.9) * w(t)), 0, 2.4);
		save('plane_hit', room(o, 0.25, { size: 0.78, tail: 0.2, low: 70 }), { fadeOut: 0.7, squeeze: 2.2 });
	}
};

/** Key down or up on a radio. */
function squelch(name, seed, length, close) {
	const r = S.rng(seed), n = sec(length), o = buf(length);
	mix(o, puff(r, 'bp', 1900, 1, 0.0005, 0.004), 0, 1);
	mix(o, apply(bp(white(n, r), 1700, 0.6), t => (close ? smooth(0, 0.01, t) * (1 - smooth(length * 0.6, length * 0.75, t)) : E(-t / 0.035))), 0, close ? 0.5 : 0.45);
	if (close) mix(o, puff(r, 'bp', 1500, 1, 0.0005, 0.005), length * 0.75, 0.9);
	else mix(o, edges(fill(sec(0.05), t => sin(TAU * 1250 * t)), 0.004, 0.01), 0.045, 0.22);
	save(name, bp(o, 1500, 0.5), { fadeOut: 0.01 });
}
const tick = (name, seed, f, tau, low) => () => {
	const r = S.rng(seed), o = buf(0.16);
	mix(o, puff(r, 'bp', f, 1.2, 0.0004, tau)); mix(o, modal(f * 0.6, [[1, 0.5, tau * 2.5], [2.3, 0.25, tau]], 0.12, r), 0, 0.7);
	if (low) mix(o, boom(low * 1.6, low, 0.01, 0.018), 0, 0.8);
	save(name, o, { fadeOut: 0.03 });
};
const small = {
	radio_in() { squelch('radio_in', 30, 0.14, false); },
	radio_out() { squelch('radio_out', 31, 0.2, true); },
	ui_click: tick('ui_click', 32, 1900, 0.006, 190),
	ui_hover: tick('ui_hover', 33, 2700, 0.003, 0),
	ui_switch() {
		const r = S.rng(34), o = buf(0.3);
		mix(o, puff(r, 'bp', 1500, 1, 0.0005, 0.006)); mix(o, clank(r, 900, 0.015), 0, 0.5);
		mix(o, puff(r, 'bp', 2300, 1, 0.0005, 0.008), 0.075, 1.2); mix(o, clank(r, 620, 0.02), 0.075, 0.6); mix(o, boom(210, 120, 0.01, 0.02), 0.075, 0.7);
		save('ui_switch', o, { fadeOut: 0.05 });
	},
	ui_dry: tick('ui_dry', 35, 1100, 0.009, 140)
};
module.exports = { ...guns, ...ground, ...plane, ...small };
function SR() { return S.SR; }
