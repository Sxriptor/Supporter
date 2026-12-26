// node Tools/Sound/recorded.js   Brass and steel cannot be faked with sines: they ring like bells.
// Cuts Tools/Sound/Recorded/*.mp3 (ElevenLabs sound effects) and writes the sounds of casings and loading to SoundSource/.
'use strict';
const path = require('path');
const { execFileSync, spawnSync } = require('child_process');
const { OUT } = require('./lib');
const at = name => path.join(__dirname, 'Recorded', name + '.mp3');
// name, recording, where it starts, seconds, tone, loudest dB
const cuts = [
	['case_105_1', 'case_105_a', 0.78, 1.5, 'highpass=f=70,lowpass=f=6500', -4],
	['case_105_2', 'case_105_b', 0.2, 1.5, 'highpass=f=70,lowpass=f=6500', -4],
	['case_40_1', 'case_40_a', 0.2, 0.85, 'highpass=f=110,lowpass=f=7000', -6],
	['case_40_2', 'case_40_b', 0.14, 0.9, 'highpass=f=110,lowpass=f=7000', -6],
	['case_25', 'case_25', 0.42, 1.5, 'highpass=f=150,lowpass=f=7500', -8],
	['reload_105', 'ram_105', 0.45, 1.6, 'highpass=f=35,lowpass=f=6000', -3],
	['clip_40', 'clip_40', 1.52, 0.6, 'highpass=f=80,lowpass=f=7000', -5]
];
for (const [name, from, start, length, tone, peak] of cuts) {
	const shape = `aformat=channel_layouts=mono,atrim=${start}:${start + length},asetpts=PTS-STARTPTS,aresample=48000,${tone},afade=t=in:d=0.003,afade=t=out:st=${length * 0.6}:d=${length * 0.4}`;
	const heard = spawnSync('ffmpeg', ['-hide_banner', '-i', at(from), '-af', shape + ',volumedetect', '-f', 'null', '-'], { encoding: 'utf8' }).stderr;
	const level = Number(/max_volume: (-?[\d.]+)/.exec(heard)[1]);
	execFileSync('ffmpeg', ['-v', 'error', '-y', '-i', at(from), '-af', `${shape},volume=${(peak - level).toFixed(2)}dB`, '-bitexact', '-c:a', 'pcm_s16le', path.join(OUT, name + '.wav')]);
	console.log(name, length + ' s');
}
