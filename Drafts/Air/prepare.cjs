// Read-only. Build a unified diff against the lead's current checkout.
const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '../..');
const read = file => fs.readFileSync(path.join(root, file), 'utf8').replace(/\r\n/g, '\n');
const blocks = [...read('Docs/AIR_HOOKS.md').matchAll(/```cpp\n([\s\S]*?)\n```/g)].map(m => m[1]);
if (blocks.length !== 9) throw Error('Check hook block order before preparing Air');
const [hud, sky, role, wing, events, fields, clear, wave, score] = blocks;
const indent = (s, n) => s.split('\n').map(line => '\t'.repeat(n) + line).join('\n');
const output = [];
function edit(name, marker, edits) {
  const file = 'Source/Gunship/' + name;
  const src = read(file);
  if (src.includes(marker)) throw Error(file + ' already contains ' + marker);
  const lines = src.split('\n');
  let delta = 0, end = 0;
  output.push('--- a/' + file, '+++ b/' + file);
  for (const [anchor, replacement] of edits) {
    const pos = src.indexOf(anchor);
    if (pos < 0 || pos !== src.lastIndexOf(anchor)) throw Error(file + ' changed near ' + anchor);
    const i = src.slice(0, pos).split('\n').length - 1;
    const old = anchor.split('\n'), next = replacement.split('\n');
    if (i - 2 < end || lines.slice(i,i+old.length).join('\n') !== anchor) throw Error(file + ' needs review');
    end = i + old.length + 2;
    output.push(`@@ -${i-1},${old.length+4} +${i-1+delta},${next.length+4} @@`,
      ...lines.slice(i-2,i).map(x=>' '+x), ...old.map(x=>'-'+x),
      ...next.map(x=>'+'+x), ...lines.slice(end-2,end).map(x=>' '+x));
    delta += next.length - old.length;
  }
}
function after(line, body, depth = 1) { return [line, line+'\n'+indent(body,depth)]; }
edit('UI/SGunshipHud.cpp','AirPilot',[
  ['\tif (Hub->Phase == EMissionPhase::Menu || UGunshipHub::IsOnFoot(Controller))', indent(hud,1)]
]);
edit('Look/SkyRig.cpp','AirPilot',[
  ['\tconst bool bOnFoot = UGunshipHub::IsOnFoot(this);',indent(sky,1)],
  ['\tif (!bOnFoot)','\tif (!UGunshipHub::IsOnFoot(this))']
]);
const menu = read('Source/Gunship/UI/SGunshipMenu.cpp');
const oldRole = menu.match(/^\t\t\/\/ Only in a build that has the ground player\n[^\n]*Gunship\.Ground[^\n]*\n\t\t\{\n[^{}]*?Choice\(TEXT\("ROLE"\)[^]*?^\t\t\}$/m);
if (!oldRole || oldRole[0].split('\n').length !== 7) throw Error('Review ROLE manually');
edit('UI/SGunshipMenu.cpp','Gunship.Air',[[oldRole[0],indent(role+'\n'+wing,2)]]);
edit('Shared/GunshipHub.h','OnAirWave',[
  after('DECLARE_MULTICAST_DELEGATE(FOnHubEvent);',events,0),
  after('\tFOnBlast OnBlast;',fields)
]);
edit('Units/UnitForce.cpp','OnClearAir',[after('void AUnitForce::ClearAll()\n{',clear)]);
edit('Mission/MissionDirector.cpp','OnAirKill',[
  after('\t\tHub->OnUnitKilled.AddUObject(this, &AMissionDirector::HandleKill);',score,2),
  after('void AMissionDirector::PlanWave(int32 Number)\n{',wave)
]);
for (const name of ['AirFlight.h','AirFlight.cpp','AirJet.cpp','AirMotion.cpp']) {
  const file = 'Source/Gunship/Air/' + name;
  if (fs.existsSync(path.join(root,file))) throw Error(file+' already exists');
  const lines = read('Drafts/Air/'+name).replace(/\n$/,'').split('\n');
  output.push('--- /dev/null','+++ b/'+file,`@@ -0,0 +1,${lines.length} @@`,...lines.map(x=>'+'+x));
}
process.stdout.write(output.join('\n')+'\n');
