// node Tools/Sound/radio.js   makes SoundSource/vo_<cue>_<take>.wav from Tools/Sound/Voices/vo_<cue>_<take>.mp3 and voices.csv,
// and writes Source/Gunship/Audio/RadioLines.inl, ShoutLines.inl and Docs/RADIO.md.
// A new line: add a row to voices.csv, put its recording in Voices, run this and import_sounds.py.
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFile } = require('child_process');
const { OUT } = require('./lib');
const HERE = path.join(__dirname, 'Voices');
const AUDIO = path.join(__dirname, '../../Source/Gunship/Audio');

function readCsv(text) {
	const rows = [];
	for (const line of text.split(/\r?\n/)) {
		if (line) rows.push([...line.matchAll(/(?:^|,)(?:"((?:[^"]|"")*)"|([^,]*))/g)].map(m => (m[1] !== undefined ? m[1].replace(/""/g, '"') : m[2])));
	}
	const [names, ...rest] = rows;
	return rest.map(row => Object.fromEntries(names.map((name, i) => [name, row[i] || ''])));
}

// On board they talk over the intercom. Everybody else is far away, on a bad radio.
const SPEAKERS = {
	'System': ['AIRCRAFT', 'clean'], 'Commander': ['COMMANDER', 'intercom'], 'Pilot': ['PILOT', 'intercom'], 'Gunner': ['GUNNER', 'intercom'],
	'Radio Operator': ['RADIO OPERATOR', 'intercom'], 'Badger Lead': ['BADGER LEAD', 'radio'], 'Badger Two': ['BADGER TWO', 'radio'],
	'Ferry One': ['FERRY ONE', 'radio'], 'Lantern': ['LANTERN', 'radio']
};
const SQUASH = 'dynaudnorm=f=120:g=5:p=0.7:m=12,acompressor=threshold=0.08:ratio=6:attack=3:release=90:makeup=3';
const TONES = {
	clean: { voice: 'highpass=f=180,lowpass=f=7000,acompressor=threshold=0.12:ratio=3:attack=4:release=90:makeup=2', hiss: 0 },
	intercom: { voice: `highpass=f=260:p=2,lowpass=f=4600:p=2,${SQUASH},volume=1.5,asoftclip=type=tanh,lowpass=f=5000`, hiss: 0.025 },
	radio: { voice: `highpass=f=350:p=2,highpass=f=350:p=2,lowpass=f=3200:p=2,lowpass=f=3200:p=2,${SQUASH},volume=2.2,asoftclip=type=tanh,highpass=f=300,lowpass=f=3400:p=2`, hiss: 0.05 },
	// Shouted across a street, heard in the world, so no radio at all
	shout: { voice: 'highpass=f=120,lowpass=f=9000,acompressor=threshold=0.15:ratio=3:attack=4:release=90:makeup=2', hiss: 0 }
};
const TRIM = 'silenceremove=start_periods=1:start_threshold=-46dB:start_silence=0.03,areverse,silenceremove=start_periods=1:start_threshold=-46dB:start_silence=0.06,areverse';

const run = (tool, args) => new Promise((done, fail) => execFile(tool, args, { encoding: 'utf8' }, (error, out, log) => (error ? fail(error) : done(out + log))));
const lines = readCsv(fs.readFileSync(path.join(__dirname, 'voices.csv'), 'utf8')).map(row => {
	const shout = row.Usage === 'Local' || row.Usage === 'Vocal effect';
	if (!shout && !SPEAKERS[row.Role]) throw new Error('No speaker for ' + row.Role);
	return { ...row, shout, name: `vo_${row.Cue}_${row.Take}`, speaker: shout ? row.Role : SPEAKERS[row.Role][0], tone: shout ? 'shout' : SPEAKERS[row.Role][1] };
});

async function make(line, seed) {
	const source = path.join(HERE, line.name + '.mp3'), tmp = path.join(os.tmpdir(), line.name + '_raw.wav'), tone = TONES[line.tone];
	const voice = `[0:a]aresample=48000,aformat=channel_layouts=mono,${TRIM},${tone.voice}`;
	const graph = tone.hiss ? `${voice}[v];anoisesrc=r=48000:c=pink:a=${tone.hiss}:seed=${seed + 7},highpass=f=500,lowpass=f=3000[n];[v][n]amix=inputs=2:normalize=0:duration=first,volume=0.25[o]` : `${voice},volume=0.25[o]`;
	await run('ffmpeg', ['-v', 'error', '-y', '-i', source, '-filter_complex', graph, '-map', '[o]', '-ar', '48000', '-ac', '1', '-c:a', 'pcm_f32le', tmp]);
	const heard = await run('ffmpeg', ['-hide_banner', '-i', tmp, '-af', 'volumedetect', '-f', 'null', '-']);
	const level = Number(/max_volume: (-?[\d.]+)/.exec(heard)[1]), length = Number(await run('ffprobe', ['-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', tmp]));
	if (!(level > -60) || !(length > 0.15)) throw new Error('Nothing to hear in ' + line.name);
	line.seconds = length;
	await run('ffmpeg', ['-v', 'error', '-y', '-i', tmp, '-af', `volume=${(-3 - level).toFixed(2)}dB,afade=t=in:d=0.01,afade=t=out:st=${Math.max(0, length - 0.04).toFixed(3)}:d=0.04`, '-bitexact', '-c:a', 'pcm_s16le', path.join(OUT, line.name + '.wav')]);
	fs.rmSync(tmp);
}

async function main() {
	const wait = lines.map((line, i) => [line, i]);
	await Promise.all(Array.from({ length: 6 }, async () => { while (wait.length) await make(...wait.shift()); }));
	const known = new Set(lines.map(line => line.name + '.wav'));
	for (const file of fs.readdirSync(OUT)) if (file.startsWith('vo_') && !known.has(file)) { fs.rmSync(path.join(OUT, file)); console.log('gone: ' + file); }
	const text = s => `TEXT("${s.replace(/\\/g, '\\\\').replace(/"/g, '\\"')}")`;
	const radio = lines.filter(line => !line.shout), shouts = lines.filter(line => line.shout);
	fs.writeFileSync(path.join(AUDIO, 'RadioLines.inl'), '// Written by Tools/Sound/radio.js: line id, take, speaker, words\n'
		+ radio.map(line => `{${text(line.Cue)}, ${line.Take}, ${text(line.speaker)}, ${text(line.Words)}},`).join('\n') + '\n');
	// What it is about is the last part of the cue: enemy_ar_cover, cry_panic
	fs.writeFileSync(path.join(AUDIO, 'ShoutLines.inl'), '// Written by Tools/Sound/radio.js: who shouts, about what, the sound\n'
		+ shouts.map(line => `{${text(line.Role)}, ${text(line.Cue.split('_').pop())}, ${text(line.name)}},`).join('\n') + '\n');
	const table = (list, last) => '| Id | Take | Words |' + (last ? ' Meaning |' : '') + '\n|---|---|---|' + (last ? '---|' : '') + '\n'
		+ list.map(line => `| ${line.Cue} | ${line.Take} | ${line.Words} |` + (last ? ` ${line.EnglishMeaning} |` : '')).join('\n') + '\n';
	const groups = list => [...new Set(list.map(line => line.speaker))].map(who => [who, list.filter(line => line.speaker === who)]);
	fs.writeFileSync(path.join(__dirname, '../../Docs/RADIO.md'), `# Radio lines
Line ids for \`UGunshipHub::Radio(id)\`. Audio/ owns the words. A line with several takes is picked at random, whoever says it. Unknown ids are ignored.

Written by Tools/Sound/radio.js from Tools/Sound/voices.csv: do not edit here. Sound files are \`vo_<id>_<take>\`.
The plane is Nightjar, the squad Badger, the helicopter Ferry One, control Lantern. All words are our own.
Voices: ElevenLabs library voices, one recording for each line in Tools/Sound/Voices.

${groups(radio).map(([who, list]) => `## ${who}\n${table(list, false)}`).join('\n')}
# Shouts on the ground
Enemies near a player on foot shout these by themselves, see Source/Gunship/Audio/EnemyVoices.h. One voice for each man, for as long as he lives.

${groups(shouts).map(([who, list]) => `## ${who}\n${table(list, true)}`).join('\n')}`);
	const all = lines.map(line => line.seconds);
	console.log(`${lines.length} lines, ${radio.length} on the radio, ${shouts.length} shouts, ${Math.min(...all).toFixed(2)} to ${Math.max(...all).toFixed(2)} s`);
}
main().catch(error => { console.error(error); process.exit(1); });
