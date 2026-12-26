// node Tools/Sound/radio.js   cuts Voices/<voice>.mp3 (one long recording for each speaker, a pause between lines) into lines,
// makes them sound like a radio, writes SoundSource/vo_<id>_<take>.wav, Source/Gunship/Audio/RadioLines.inl and Docs/RADIO.md
'use strict';
const fs = require('fs');
const path = require('path');
const { execFileSync, spawnSync } = require('child_process');
const { OUT } = require('./lib');
const VOICES = require('./radio_lines');
const HERE = path.join(__dirname, 'Voices');
const plain = s => s.replace(/\[[^\]]*\]\s*/g, '');
const written = [];

for (const [voice, info] of Object.entries(VOICES)) {
	const source = path.join(HERE, voice + '.mp3');
	const takes = info.lines.flatMap(([id, ...words]) => words.map((w, i) => ({ id, take: i + 1, words: plain(w) })));
	const log = spawnSync('ffmpeg', ['-hide_banner', '-i', source, '-af', 'silencedetect=noise=-42dB:d=0.25', '-f', 'null', '-'], { encoding: 'utf8' }).stderr;
	const total = Number(execFileSync('ffprobe', ['-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', source], { encoding: 'utf8' }));
	const starts = [...log.matchAll(/silence_start: (-?[\d.]+)/g)].map(m => Number(m[1])), ends = [...log.matchAll(/silence_end: ([\d.]+)/g)].map(m => Number(m[1]));
	const inner = starts.map((s, i) => ({ s: Math.max(0, s), e: ends[i] ?? total })).filter(g => g.s > 0.3 && g.e < total - 0.05);
	// With word times (Voices/<voice>.json, from a transcription) the pause just before each line's first word, otherwise the longest pauses
	const timed = path.join(HERE, voice + '.json');
	let cuts;
	if (fs.existsSync(timed)) {
		const raw = JSON.parse(fs.readFileSync(timed, 'utf8')), words = (raw.words || raw).filter(w => w.type === 'word'), first = [];
		words.forEach((w, i) => { if (i > 1 && w.text !== '[long' && !/[\[\]]/.test(w.text)) { let k = i - 1; while (k > 0 && /[\[\]]/.test(words[k].text) && words[k].text !== 'pause]') k--; if (words[k].text === 'pause]') first.push(w.start); } });
		if (first.length !== takes.length - 1) throw new Error(`${voice}: ${first.length + 1} timed lines for ${takes.length}`);
		cuts = first.map(at => inner.reduce((a, g) => (Math.abs(g.e - at) < Math.abs(a.e - at) ? g : a)));
		cuts.forEach((g, i) => { if (Math.abs(g.e - first[i]) > 0.5 || cuts.indexOf(g) !== i) throw new Error(`${voice}: no pause before line ${i + 2}`); });
		console.log(`${voice}: ${takes.length} lines cut by word times`);
	} else {
		inner.sort((a, b) => (b.e - b.s) - (a.e - a.s));
		cuts = inner.slice(0, takes.length - 1);
		const last = cuts[cuts.length - 1], next = inner[takes.length - 1] || { s: 0, e: 0 }, margin = last.e - last.s - next.e + next.s;
		if (cuts.length !== takes.length - 1 || margin < 0.3) throw new Error(`${voice}: the pauses do not show where the lines are`);
		cuts.sort((a, b) => a.s - b.s);
		console.log(`${voice}: ${takes.length} lines, their pauses are at least ${margin.toFixed(2)} s longer than those inside a line`);
	}
	takes.forEach((t, i) => {
		const from = Math.max(0, i ? cuts[i - 1].e - 0.05 : 0), to = i < cuts.length ? cuts[i].s + 0.09 : total;
		t.pace = t.words.length / (to - from);
		const name = `vo_${t.id}_${t.take}`, length = to - from;
		// Narrow band, squashed, a little torn, with a hiss under it
		execFileSync('ffmpeg', ['-v', 'error', '-y', '-ss', String(from), '-t', String(length), '-i', source, '-f', 'lavfi', '-t', String(length), '-i', `anoisesrc=r=48000:c=pink:a=0.05:seed=${i + 7}`, '-filter_complex',
			'[0:a]aresample=48000,aformat=channel_layouts=mono,highpass=f=350:p=2,highpass=f=350:p=2,lowpass=f=3200:p=2,lowpass=f=3200:p=2,dynaudnorm=f=120:g=5:p=0.7:m=12,'
			+ 'acompressor=threshold=0.08:ratio=6:attack=3:release=90:makeup=3,volume=2.2,asoftclip=type=tanh,highpass=f=300,lowpass=f=3400:p=2[v];'
			+ '[1:a]highpass=f=500,lowpass=f=3000[n];[v][n]amix=inputs=2:normalize=0,'
			+ `afade=t=in:d=0.01,afade=t=out:st=${(length - 0.04).toFixed(3)}:d=0.04,volume=0.25[o]`,
			'-map', '[o]', '-ar', '48000', '-ac', '1', '-c:a', 'pcm_f32le', '-f', 'wav', path.join(HERE, 'tmp.wav')]);
		const level = /max_volume: (-?[\d.]+)/.exec(spawnSync('ffmpeg', ['-hide_banner', '-i', path.join(HERE, 'tmp.wav'), '-af', 'volumedetect', '-f', 'null', '-'], { encoding: 'utf8' }).stderr);
		if (!level) throw new Error('No level for ' + name);
		execFileSync('ffmpeg', ['-v', 'error', '-y', '-i', path.join(HERE, 'tmp.wav'), '-af', `volume=${(-3 - Number(level[1])).toFixed(2)}dB`, '-bitexact', '-c:a', 'pcm_s16le', path.join(OUT, name + '.wav')]);
		written.push({ name, from: from.toFixed(2), sec: length.toFixed(2), pace: t.pace.toFixed(1), words: t.words });
	});
	info.takes = takes;
}
fs.rmSync(path.join(HERE, 'tmp.wav'));
console.table(written);

const all = Object.values(VOICES);
fs.writeFileSync(path.join(__dirname, '../../Source/Gunship/Audio/RadioLines.inl'), '// Written by Tools/Sound/radio.js: line id, take, speaker, words\n'
	+ all.flatMap(v => v.takes.map(t => `{TEXT("${t.id}"), ${t.take}, TEXT("${v.speaker}"), TEXT("${t.words}")},`)).join('\n') + '\n');
fs.writeFileSync(path.join(__dirname, '../../Docs/RADIO.md'), `# Radio lines
Line ids for \`UGunshipHub::Radio(id)\`. Audio/ owns the words. A line with several takes is picked at random. Unknown ids are ignored.

Written by Tools/Sound/radio.js from Tools/Sound/radio_lines.js: do not edit here. Sound files are \`vo_<id>_<take>\`.
The plane is Nightjar, the squad Badger, the helicopter Ferry One, control Lantern. All words are our own.
Voices: ElevenLabs library voices, model eleven_v4, one recording for each speaker in Tools/Sound/Voices.

` + all.map(v => `## ${v.speaker}\nVoice: ${v.voice}\n\n| Id | Take | Words |\n|---|---|---|\n` + v.takes.map(t => `| ${t.id} | ${t.take} | ${t.words} |`).join('\n') + '\n').join('\n'));
