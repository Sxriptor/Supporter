// node Tools/Sound/analyse.js   measures SoundSource/*.wav, since a script cannot listen
'use strict';
const fs = require('fs');
const path = require('path');
const { execFileSync, spawnSync } = require('child_process');
const { OUT, SR, hp } = require('./lib');
const LOOPS = /(_loop$|^music_|^amb_)/;
const dB = v => (20 * Math.log10(Math.max(v, 1e-9))).toFixed(1);
const rms = a => Math.sqrt(a.reduce((s, v) => s + v * v, 0) / a.length);
const rows = []; let total = 0;
for (const file of fs.readdirSync(OUT).filter(f => f.endsWith('.wav')).sort()) {
	const full = path.join(OUT, file), name = file.slice(0, -4), loop = LOOPS.test(name); total += fs.statSync(full).size;
	const p = JSON.parse(execFileSync('ffprobe', ['-v', 'error', '-show_streams', '-of', 'json', full])).streams[0];
	const raw = execFileSync('ffmpeg', ['-v', 'error', '-i', full, '-f', 's16le', '-'], { maxBuffer: 1 << 28 });
	const n = raw.length / 2 / p.channels, ch = Array.from({ length: p.channels }, (_, c) => Float64Array.from({ length: n }, (_, i) => raw.readInt16LE((i * p.channels + c) * 2) / 32768));
	const problems = [];
	let peak = 0, dc = 0, edge = 0, clipped = 0, step = 0;
	for (const c of ch) {
		for (const v of c) { peak = Math.max(peak, Math.abs(v)); if (Math.abs(v) > 0.999) clipped++; }
		dc = Math.max(dc, Math.abs(c.reduce((a, b) => a + b, 0) / n));
		if (loop) {
			// The bend over the joint, against the larger bends within 50 ms on both sides
			const at = i => c[((i % n) + n) % n], bend = i => Math.abs(at(i) - 2 * at(i - 1) + at(i - 2));
			const near = []; for (let i = -2400; i < 2400; i++) if (Math.abs(i) > 4) near.push(bend(i));
			near.sort((a, b) => a - b);
			edge = Math.max(edge, Math.max(bend(0), bend(1)) / near[Math.floor(near.length * 0.99)]);
			step = Math.max(step, Math.abs(20 * Math.log10(rms(c.slice(-4800)) / rms(c.slice(0, 4800)))));
		} else edge = Math.max(edge, Math.abs(c[0]), Math.abs(c[n - 1]));
	}
	const text = spawnSync('ffmpeg', ['-hide_banner', '-nostats', '-i', full, '-af', 'apad=whole_dur=3,ebur128', '-f', 'null', '-'], { encoding: 'utf8' }).stderr;
	const lufs = (/Integrated loudness:\s+I:\s+(-?[\d.]+)/.exec(text) || [0, '?'])[1];
	if (p.sample_rate !== String(SR) || p.codec_name !== 'pcm_s16le') problems.push('format');
	if (clipped) problems.push('clipped');
	if (Math.abs(20 * Math.log10(peak) + 3) > 0.3) problems.push('peak');
	if (dc > 0.001) problems.push('dc');
	if (edge > (loop ? 1.5 : 0.002)) problems.push('edge');
	if (step > 6) problems.push('level jump');
	// above200 is what a small speaker can show. edge: for loops 1 is as smooth as the rest, otherwise the first or last sample
	rows.push({ name, ch: p.channels, sec: (n / SR).toFixed(2), peak: dB(peak), rms: dB(Math.max(...ch.map(rms))), above200: dB(Math.max(...ch.map(c => rms(hp(c, 200))))), lufs, dc: dc.toFixed(5), edge: edge.toFixed(3), step: loop ? step.toFixed(1) : '', problems: problems.join(', ') });
}
console.table(rows);
console.log((total / 1e6).toFixed(1) + ' MB');
