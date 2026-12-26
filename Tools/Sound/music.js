// A slow, dark pad for the menu and two endings. Original, stereo.
'use strict';
const S = require('./lib');
const { sec, buf, smooth, apply, fill, lp, bp, pink, mix, sweep, save, hz, Desk, TAU } = S;
const E = Math.exp;
const drum = (f, tau) => sweep(tau * 6, t => f * (1 + 1.2 * E(-t / 0.03)), t => smooth(0, 0.006, t) * E(-t / tau));
function chord(d, r, at, length, notes, gain, attack = 2, release = 3) {
	notes.forEach((n, i) => d.add(S.pad(hz(n), length, r, attack, release), at, gain * (i ? 0.8 : 1), (i % 2 ? 1 : -1) * i * 0.18, 0.5));
}
module.exports = {
	// Eight chords of 6 seconds over one low D
	music_menu() {
		const r = S.rng(201), len = 48, n = sec(len), d = new Desk(len, true);
		const chords = [['D3', 'A3', 'D4', 'F4'], ['D3', 'A3', 'C4', 'F4'], ['Bb2', 'F3', 'D4', 'E4'], ['Bb2', 'G3', 'D4', 'F4'],
			['G2', 'D3', 'Bb3', 'D4'], ['G2', 'Eb3', 'Bb3', 'D4'], ['A2', 'E3', 'A3', 'D4'], ['A2', 'E3', 'G3', 'Db4']];
		chords.forEach((c, i) => chord(d, r, i * 6, 5, c, 0.2));
		const swell = S.wander(len, 0.25, r), f = Math.round(hz('D2') * len) / len;
		d.add(fill(n, t => (Math.sin(TAU * f * t) + 0.4 * Math.sin(TAU * f * 2 * t) + 0.5 * Math.sin(TAU * (f + 1 / 12) * t)) * (0.6 + 0.4 * swell(t))), 0, 0.13, 0, 0.05);
		// Air, and a far pulse like a rotor heard through a wall
		d.add(apply(bp(pink(n, r, true), 520, 0.7, true), t => 0.4 + 0.6 * swell(t + 9)), 0, 0.1, 0.2, 0.2);
		for (let b = 0; b < 48; b++) { d.add(drum(46, 0.12), b, b % 4 ? 0.13 : 0.24, 0, 0.12); if (b % 4 === 3) d.add(drum(58, 0.08), b + 0.5, 0.1, 0, 0.12); }
		for (const [at, note] of [[4, 'A4'], [10, 'F4'], [16, 'E4'], [22, 'D4'], [29, 'Bb4'], [34, 'A4'], [40, 'D4'], [45, 'Db4']]) d.add(S.bell(hz(note), 2.2), at, 0.055, 0.35, 0.9);
		save('music_menu', d.finish({ size: 0.9 }), { loop: true });
	},
	sting_win() {
		const r = S.rng(202), d = new Desk(7.5, false);
		d.add(drum(50, 0.3), 0, 0.6, 0, 0.3); d.add(drum(50, 0.3), 1.5, 0.6, 0, 0.3);
		chord(d, r, 0, 1.3, ['D3', 'A3', 'D4', 'F4'], 0.26, 0.15, 0.6); chord(d, r, 1.5, 3, ['D2', 'D3', 'A3', 'D4', 'F#4', 'A4'], 0.26, 0.2, 2.6);
		for (const [at, note, len] of [[0, 'D4', 0.5], [0.75, 'E4', 0.5], [1.5, 'F#4', 2.4]]) d.add(S.horn(hz(note), len, { bright: 0.5, attack: 0.1, release: 0.8 }), at, 0.2, 0.1, 0.5);
		save('sting_win', d.finish({ size: 0.86 }), { fadeOut: 1.5, squeeze: 1.2 });
	},
	sting_lost() {
		const r = S.rng(203), d = new Desk(7.5, false);
		d.add(drum(42, 0.5), 0, 0.8, 0, 0.3); d.add(drum(42, 0.5), 2, 0.5, 0, 0.3);
		chord(d, r, 0, 1.8, ['D3', 'F3', 'A3', 'D4'], 0.26, 0.2, 1); chord(d, r, 2, 2.6, ['Bb1', 'Bb2', 'F3', 'Bb3', 'Db4'], 0.28, 0.4, 2.6);
		for (const [at, note, len] of [[0, 'A3', 1.2], [1.4, 'F3', 0.4], [2, 'Db3', 2.4]]) d.add(S.horn(hz(note), len, { bright: 0.35, attack: 0.15, release: 1 }), at, 0.2, -0.1, 0.5);
		d.add(lp(pink(sec(7), r), 120), 0, 0.12, 0, 0.1);
		save('sting_lost', d.finish({ size: 0.88 }), { fadeOut: 1.8, squeeze: 1.2 });
	}
};
