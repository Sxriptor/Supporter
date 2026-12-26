// Small offline synthesizer: noise, filters, plucks, bars, voices, reverb and WAV files. No packages needed.
'use strict';
const fs = require('fs');
const path = require('path');

const SR = 48000;
const TAU = Math.PI * 2;
const OUT = path.resolve(__dirname, '../../SoundSource');

const sec = s => Math.round(s * SR);
const buf = s => new Float64Array(sec(s));
const clamp = (x, a, b) => Math.min(b, Math.max(a, x));
const lerp = (a, b, t) => a + (b - a) * t;
const smooth = (a, b, x) => { const t = clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); };
/** Straight lines through [time, value] points. */
function curve(points, t) {
	if (t <= points[0][0]) return points[0][1];
	for (let i = 1; i < points.length; i++) {
		if (t < points[i][0]) return lerp(points[i - 1][1], points[i][1], (t - points[i - 1][0]) / (points[i][0] - points[i - 1][0]));
	}
	return points[points.length - 1][1];
}

/** The same numbers on every run, so a file only changes when its recipe does. */
function rng(seed) {
	let a = seed >>> 0;
	const next = () => {
		a = (a + 0x6D2B79F5) >>> 0;
		let t = Math.imul(a ^ (a >>> 15), 1 | a);
		t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
		return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
	};
	next.range = (lo, hi) => lo + (hi - lo) * next();
	next.pick = list => list[Math.floor(next() * list.length)];
	return next;
}

function white(n, r) { const o = new Float64Array(n); for (let i = 0; i < n; i++) o[i] = r() * 2 - 1; return o; }
/** Fill a buffer from f(time, index). */
function fill(n, f) { const o = new Float64Array(n); for (let i = 0; i < n; i++) o[i] = f(i / SR, i); return o; }
function apply(b, f) { for (let i = 0; i < b.length; i++) b[i] *= f(i / SR, i); return b; }

/**
 * State variable filter. freq and q may be functions of time. With wrap the input counts as periodic: it runs
 * until it has settled and only the last round is kept, so the output loops without a seam.
 */
function filter(x, type, freq, q = 0.707, wrap = false) {
	const n = x.length, y = new Float64Array(n);
	const F = typeof freq === 'function' ? freq : null, Q = typeof q === 'function' ? q : null;
	let s1 = 0, s2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 0;
	const set = t => {
		const g = Math.tan(Math.PI * clamp(F ? F(t) : freq, 5, SR * 0.45) / SR);
		k = 1 / (Q ? Q(t) : q);
		a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2;
	};
	set(0);
	for (let round = wrap ? 0 : 1; round < 2; round++) {
		for (let i = 0; i < n; i++) {
			if ((F || Q) && i % 16 === 0) set(i / SR);
			const v3 = x[i] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
			s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
			y[i] = type === 'lp' ? v2 : type === 'bp' ? k * v1 : x[i] - k * v1 - v2;
		}
	}
	return y;
}
const lp = (x, f, q, w) => filter(x, 'lp', f, q, w);
const hp = (x, f, q, w) => filter(x, 'hp', f, q, w);
const bp = (x, f, q, w) => filter(x, 'bp', f, q, w);

/** Minus 3 dB per octave, by Paul Kellet's well known filter. */
function pink(n, r, wrap = false) {
	const w = white(n, r), o = new Float64Array(n);
	let b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
	for (let round = wrap ? 0 : 1; round < 2; round++) for (let i = 0; i < n; i++) {
		const x = w[i];
		b0 = 0.99886 * b0 + x * 0.0555179; b1 = 0.99332 * b1 + x * 0.0750759; b2 = 0.969 * b2 + x * 0.153852;
		b3 = 0.8665 * b3 + x * 0.3104856; b4 = 0.55 * b4 + x * 0.5329522; b5 = -0.7616 * b5 - x * 0.016898;
		o[i] = 0.11 * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + x * 0.5362); b6 = x * 0.115926;
	}
	return o;
}

/** A smooth random line between 0 and 1 with about `rate` turns a second. Loops over `length` seconds. */
function wander(length, rate, r) {
	const count = Math.max(3, Math.round(length * rate)), v = Array.from({ length: count }, () => r());
	return t => {
		const p = ((t / length) % 1 + 1) % 1 * count, i = Math.floor(p), f = p - i;
		const s = f * f * (3 - 2 * f);
		return lerp(v[i % count], v[(i + 1) % count], s);
	};
}

function mix(to, from, at = 0, gain = 1, wrap = false) {
	const start = Math.round(at * SR), n = to.length;
	for (let i = 0; i < from.length; i++) {
		let j = start + i;
		if (wrap) j = ((j % n) + n) % n; else if (j < 0) continue; else if (j >= n) break;
		to[j] += from[i] * gain;
	}
	return to;
}

/** A sine that slides, for thumps and chirps. */
function sweep(length, freq, amp) {
	let p = 0;
	return fill(sec(length), t => { p += freq(t) / SR; return Math.sin(TAU * p) * amp(t); });
}

/** Struck solid thing: modes are [ratio, level, decay seconds]. */
function modal(freq, modes, length, r) {
	const o = buf(length);
	for (const [ratio, level, tau] of modes) {
		const f = freq * ratio;
		if (f > SR * 0.42) continue;
		const ph = r ? r() * 0.4 : 0;
		const w = TAU * f / SR, d = Math.exp(-1 / (tau * SR));
		let e = level;
		for (let i = 0; i < o.length; i++) { o[i] += Math.sin(w * i + ph) * e; e *= d; }
	}
	// Starts at exactly 0 and fades out instead of stopping
	return edges(o, 0.0008, Math.min(0.03, length * 0.2));
}

function edges(b, fadeIn, fadeOut) {
	const a = Math.max(1, sec(fadeIn)), z = Math.max(1, sec(fadeOut)), n = b.length;
	for (let i = 0; i < a && i < n; i++) b[i] *= 0.5 - 0.5 * Math.cos(Math.PI * i / a);
	for (let i = 0; i < z && i < n; i++) b[n - 1 - i] *= 0.5 - 0.5 * Math.cos(Math.PI * i / z);
	return b;
}

/** Knock of stone on stone. */
function knock(freq, length, r) {
	const o = modal(freq, [1, 1.47, 2.09, 2.56, 3.17, 4.3].map((m, i) => [m * r.range(0.96, 1.04), 0.8 / (1 + i * 0.6), length * r.range(0.12, 0.24) / (1 + i * 0.5)]), length, r);
	const n = apply(bp(white(o.length, r), Math.min(freq * 2.5, 9000), 0.8), t => Math.exp(-t / (length * 0.06)));
	return edges(mix(o, n, 0, 1.1), 0.0004, length * 0.3);
}

/** Plucked string (Karplus-Strong with an exact pitch). bright 0..1. */
function pluck(freq, length, r, { bright = 0.5, t60 = 3, pick = 0.18 } = {}) {
	const n = sec(length), o = new Float64Array(n), period = SR / freq;
	const damp = lerp(0.5, 0.12, bright);
	// The damping filter delays by `damp` samples, an allpass makes up the fraction
	let whole = Math.floor(period - damp - 0.1);
	const frac = period - damp - whole, c = (1 - frac) / (1 + frac);
	const rho = Math.pow(0.001, 1 / (freq * t60));
	let seed = lp(white(whole, r), lerp(900, 7000, bright), 0.6);
	const shift = Math.max(1, Math.round(whole * pick));
	const comb = seed.map((v, i) => v - 0.8 * seed[(i - shift + whole) % whole]);
	const mean = comb.reduce((a, b) => a + b, 0) / whole;
	const line = Float64Array.from(comb, v => v - mean);
	let peak = 0; for (const v of line) peak = Math.max(peak, Math.abs(v));
	for (let i = 0; i < whole; i++) line[i] /= peak || 1;
	let pos = 0, last = 0, ax = 0, ay = 0;
	for (let i = 0; i < n; i++) {
		const v = line[pos];
		const d = rho * ((1 - damp) * v + damp * last); last = v;
		const a = c * d + ax - c * ay; ax = d; ay = a;
		line[pos] = a; pos = (pos + 1) % whole;
		o[i] = v;
	}
	// A hint of a wooden body
	const body = bp(o, 210, 1.6), air = bp(o, 105, 2);
	for (let i = 0; i < n; i++) o[i] = o[i] * 0.8 + body[i] * 0.5 + air[i] * 0.35;
	return edges(o, 0.0015, Math.min(0.12, length * 0.3));
}

/** Wooden bar with a soft mallet. */
function marimba(freq, r, { hard = 0.4, ring = 1 } = {}) {
	const tau = clamp(0.42 * Math.pow(262 / freq, 0.65), 0.07, 0.9) * ring;
	const o = modal(freq, [[1, 1, tau], [3.93, 0.22 * hard + 0.05, tau * 0.28], [9.6, 0.16 * hard, tau * 0.09]], Math.min(3.5, tau * 6));
	const tick = apply(bp(white(sec(0.03), r), 900 + 1500 * hard, 0.8), t => Math.exp(-t / 0.005));
	mix(o, edges(tick, 0.0005, 0.01), 0, 0.25 * hard);
	return o;
}

/** Little bell. */
function bell(freq, ring = 1) {
	return modal(freq, [[1, 1, 0.9 * ring], [2.76, 0.28, 0.4 * ring], [5.4, 0.12, 0.16 * ring]], Math.min(4, 4.5 * ring));
}

const TABLE = 4096;
function table(levels) {
	const t = new Float64Array(TABLE + 1);
	for (let h = 0; h < levels.length; h++) for (let i = 0; i <= TABLE; i++) t[i] += levels[h] * Math.sin(TAU * (h + 1) * i / TABLE);
	return t;
}
const look = (t, p) => { const x = (p - Math.floor(p)) * TABLE, i = x | 0; return t[i] + (t[i + 1] - t[i]) * (x - i); };

const PAD = table([1, 0.42, 0.2, 0.1, 0.05, 0.025]);
/** Soft pad note, returned as [left, right]. */
function pad(freq, length, r, attack = 1.2, release = 1.8) {
	const n = sec(length + release), L = new Float64Array(n), R = new Float64Array(n);
	for (const [cents, side] of [[-6, 0.15], [0, 0.5], [6.5, 0.85]]) {
		const f = freq * Math.pow(2, cents / 1200), rate = r.range(0.13, 0.3), off = r();
		let p = r();
		for (let i = 0; i < n; i++) {
			const t = i / SR;
			p += f * (1 + 0.0012 * Math.sin(TAU * (rate * t + off))) / SR;
			const e = smooth(0, attack, t) * (1 - smooth(length, length + release, t));
			const v = look(PAD, p) * e / 3;
			L[i] += v * (1 - side); R[i] += v * side;
		}
	}
	return [L, R];
}

/** Breathy wooden flute. bend: starts this many semitones off. */
function flute(freq, length, r, { breath = 0.25, vib = 0.006, attack = 0.09, release = 0.25, bend = -0.4 } = {}) {
	const n = sec(length + release), T = table([1, 0.18, 0.09, 0.02]);
	const air = bp(white(n, r), freq * 2, 2.2);
	let p = 0;
	return edges(fill(n, (t, i) => {
		const v = vib * smooth(0.25, 0.9, t) * Math.sin(TAU * 4.8 * t);
		p += freq * Math.pow(2, bend * Math.exp(-t / 0.05) / 12) * (1 + v) / SR;
		const e = smooth(0, attack, t) * (1 - smooth(length, length + release, t));
		return (look(T, p) * (1 + v * 12) + air[i] * breath) * e;
	}), 0.002, 0.01);
}

/** Horn: the louder, the brighter. pitch(t) multiplies the frequency. */
function horn(freq, length, { attack = 0.06, release = 0.18, bright = 1, pitch = null, wah = null, vib = 0.004 } = {}) {
	const n = sec(length + release), o = new Float64Array(n);
	const top = Math.min(16, Math.floor(15000 / freq));
	let p = 0;
	for (let i = 0; i < n; i++) {
		const t = i / SR;
		p += freq * (pitch ? pitch(t) : 1) * (1 + vib * smooth(0.3, 0.8, t) * Math.sin(TAU * 5.2 * t)) / SR;
		const e = smooth(0, attack, t) * (1 - smooth(length, length + release, t)) * (0.8 + 0.2 * Math.exp(-t / 0.15));
		if (e <= 0) continue;
		const b = bright * e * (wah ? wah(t) : 1), step = 0.38 + 0.42 * clamp(b, 0, 1);
		let g = 1, s = 0;
		for (let h = 1; h <= top; h++) { s += g * Math.sin(TAU * h * p); g *= step; }
		o[i] = s * e * 0.5;
	}
	return edges(o, 0.002, 0.01);
}

/**
 * Animal voice: a throat pulse and breath through moving formants.
 * f0, amp, breath, growl are functions of time; formants is a list of [frequency(t), bandwidth, level].
 */
function voice(length, r, { f0, amp, formants, breath = () => 0.1, growl = () => 0, growlRate = 27, jitter = 0.01, open = 0.6 }) {
	const n = sec(length), src = new Float64Array(n), noise = white(n, r);
	const shake = wander(length, 45, r), rough = wander(length, growlRate, r);
	let p = 0, last = 0, sub = 0;
	for (let i = 0; i < n; i++) {
		const t = i / SR, f = f0(t) * (1 + jitter * (shake(t) * 2 - 1));
		p += f / SR; if (p >= 1) { p -= 1; sub = 1 - sub; }
		// Rosenberg pulse, differentiated: opens slowly, closes fast
		const x = p / open, g = x < 0.7 ? 0.5 - 0.5 * Math.cos(Math.PI * x / 0.7) : x < 1 ? Math.cos(Math.PI / 2 * (x - 0.7) / 0.3) : 0;
		const d = (g - last) * SR / f * 0.12; last = g;
		const gr = growl(t);
		src[i] = (d * (1 - gr * 0.55 * sub) + noise[i] * breath(t) * (0.35 + 0.65 * g)) * (1 - gr * 0.75 * rough(t));
	}
	const o = new Float64Array(n);
	for (const [freq, width, level] of formants) mix(o, bp(src, freq, t => (typeof freq === 'function' ? freq(t) : freq) / width), 0, level);
	return edges(apply(o, amp), 0.004, 0.02);
}

/** Room after Freeverb. Returns only the wet part. With wrap it loops. */
function reverb(L, R, { size = 0.8, damp = 0.35, tail = 1, wrap = false, pre = 0.012, low = 150 } = {}) {
	const n = L.length + (wrap ? 0 : sec(tail)), out = [];
	const input = new Float64Array(n), delay = sec(pre);
	for (let i = 0; i < L.length; i++) {
		const j = i + delay; if (j < n) input[j] = (L[i] + R[i]) * 0.5; else if (wrap) input[j - n] = (L[i] + R[i]) * 0.5;
	}
	const dry = hp(input, low, 0.7, wrap);
	for (const spread of [0, 25]) {
		const combs = [1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617].map(d => ({ b: new Float64Array(Math.round((d + spread) * 1.088)), p: 0, s: 0 }));
		const alls = [556, 441, 341, 225].map(d => ({ b: new Float64Array(Math.round((d + spread) * 1.088)), p: 0 }));
		const o = new Float64Array(n);
		for (let round = wrap ? 0 : 2; round < 3; round++) for (let i = 0; i < n; i++) {
			let v = 0;
			for (const c of combs) {
				const y = c.b[c.p]; c.s = y * (1 - damp) + c.s * damp;
				c.b[c.p] = dry[i] + c.s * size; if (++c.p === c.b.length) c.p = 0; v += y;
			}
			v *= 0.125;
			for (const a of alls) { const y = a.b[a.p], x = v + y * 0.5; a.b[a.p] = x; v = y - x * 0.5; if (++a.p === a.b.length) a.p = 0; }
			o[i] = v;
		}
		out.push(o);
	}
	return out;
}
/** One channel with a little room around it. */
function room(b, amount = 0.2, options = {}) {
	const o = { size: 0.7, tail: 0.5, ...options }, [wet] = reverb(b, b, o), res = new Float64Array(wet.length);
	mix(res, b); mix(res, wet, 0, amount * 2.5);
	return o.wrap ? res : edges(res, 0.0002, Math.min(0.2, o.tail * 0.6));
}

/** Rounds off peaks, for more body at the same peak. */
function drive(b, amount) {
	let peak = 0; for (const v of b) peak = Math.max(peak, Math.abs(v));
	const k = amount / (peak || 1), g = 1 / Math.tanh(amount);
	return b.map(v => Math.tanh(v * k) * g);
}

/** Stereo mixing desk with a reverb send. */
class Desk {
	constructor(length, wrap) { this.n = sec(length); this.wrap = wrap; for (const k of ['L', 'R', 'sL', 'sR']) this[k] = new Float64Array(this.n); }
	add(b, at, gain, pan = 0, send = 0.2) {
		const a = (pan + 1) * Math.PI / 4, [l, r] = Array.isArray(b) ? b : [b, b];
		const gl = Math.cos(a) * gain * 1.414, gr = Math.sin(a) * gain * 1.414;
		mix(this.L, l, at, gl, this.wrap); mix(this.R, r, at, gr, this.wrap);
		if (send > 0) { mix(this.sL, l, at, gl * send, this.wrap); mix(this.sR, r, at, gr * send, this.wrap); }
	}
	finish(options = {}) {
		const [l, r] = reverb(this.sL, this.sR, { size: 0.84, damp: 0.3, wrap: this.wrap, tail: 0, ...options });
		mix(this.L, l, 0, 2.2); mix(this.R, r, 0, 2.2);
		return [this.L, this.R];
	}
}

const PEAK = Math.pow(10, -3 / 20);
/** Removes DC, levels the peak and writes 16 bit. Loops must arrive periodic; other sounds get clean edges. */
function save(name, channels, { loop = false, fadeOut = 0.02, fadeIn = 0.0005, lowCut = 25, squeeze = 0 } = {}) {
	let ch = (Array.isArray(channels) ? channels : [channels]).map(c => hp(c, lowCut, 0.707, loop));
	if (squeeze) ch = ch.map(c => drive(c, squeeze));
	ch = ch.map(c => { const m = c.reduce((a, b) => a + b, 0) / c.length; return c.map(v => v - m); });
	if (!loop) ch.forEach(c => edges(c, fadeIn, fadeOut));
	let peak = 0; for (const c of ch) for (const v of c) peak = Math.max(peak, Math.abs(v));
	const n = ch[0].length, bytes = n * ch.length * 2, out = Buffer.alloc(44 + bytes), g = PEAK / peak * 32767;
	out.write('RIFF', 0); out.writeUInt32LE(36 + bytes, 4); out.write('WAVEfmt ', 8); out.writeUInt32LE(16, 16);
	out.writeUInt16LE(1, 20); out.writeUInt16LE(ch.length, 22); out.writeUInt32LE(SR, 24); out.writeUInt32LE(SR * ch.length * 2, 28);
	out.writeUInt16LE(ch.length * 2, 32); out.writeUInt16LE(16, 34); out.write('data', 36); out.writeUInt32LE(bytes, 40);
	let at = 44;
	for (let i = 0; i < n; i++) for (const c of ch) { out.writeInt16LE(Math.round(c[i] * g), at); at += 2; }
	fs.mkdirSync(OUT, { recursive: true });
	fs.writeFileSync(path.join(OUT, name + '.wav'), out);
	console.log(`${name}  ${(n / SR).toFixed(2)} s`);
}

const NOTES = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
/** "F#4" to hertz. */
function hz(note) {
	const m = /^([A-G])([#b]?)(-?\d)$/.exec(note);
	if (!m) throw new Error('Bad note ' + note);
	return 440 * Math.pow(2, (NOTES[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0) + (Number(m[3]) - 4) * 12 - 9) / 12);
}

module.exports = { SR, TAU, OUT, sec, buf, clamp, lerp, smooth, curve, rng, white, pink, fill, apply, lp, hp, bp, wander, mix, sweep, modal, edges, knock,
	pluck, marimba, bell, pad, flute, horn, voice, reverb, room, drive, Desk, save, hz };
