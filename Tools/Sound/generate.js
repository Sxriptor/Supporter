// node Tools/Sound/generate.js [names...]   writes SoundSource/*.wav, all of them without names. The voices come from radio.js.
'use strict';
const recipes = { ...require('./sfx'), ...require('./music') };
const names = process.argv.slice(2);
for (const name of names) if (!recipes[name]) throw new Error('No recipe for ' + name);
for (const name of names.length ? names : Object.keys(recipes)) recipes[name]();
