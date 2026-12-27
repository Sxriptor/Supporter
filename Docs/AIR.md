# Helicopter and jet: briefing for the agent that builds them

## What the user wants
Add a helicopter and a jet. Not only as enemies: also as vehicles the player can fly instead of the gunship. Later two friends play together in any
mix: one in the gunship and one in the helicopter or jet, or both in jets, and so on. Low poly, Unturned-like, quick to get into, fun before realistic.

## What to build
1. **Player helicopter.** First person from the cockpit, with a key for an outside view. Easy to fly: it holds height and levels itself when you let go.
   Nose gun, unguided rockets, flares.
2. **Player jet.** Same views. Arcade flying with throttle and boost, no spin or hard stall. Cannon, bombs or rockets for the ground, a heat-seeking
   missile for the air, flares.
3. **Enemy helicopter and enemy jet.** The helicopter hunts the squad and can hurt the gunship. The jet makes passes at whoever flies.
   Both can be shot down by every player weapon that can reach them, and by a friendly aircraft. They warn before they hurt: the player must have time to react.
4. **Friendly AI pilot** for both, so that a player in the gunship can have a wingman now, and the seat can go to a friend later.
5. **A role** the menu can choose: gunship, squad (made by another agent), helicopter, jet. When the player flies, the mission stays the same: the squad
   crosses the town to its pick-up and must be protected.

Do them in this order and make each one complete before the next: player helicopter, enemy helicopter, player jet, enemy jet, wingman.

## Two players
There is no networking in the game yet. Do not write it: it will be done for the whole game at once. But make it easy:
- A pawn holds its own controls, weapons and camera. Nothing in the simulation asks for player 0. Only HUD, camera and sound may.
- Aircraft state (place, speed, health, ammunition) changes in one place, from a small struct of inputs that a player or an AI fills in.
- Any number of aircraft of each type can exist at once, with either team.

## Where to work
Three agents use this folder at the same time: the lead (Claude, all existing folders), one for the player on foot (`Source/Gunship/Ground/`, works in its
own copy and lands soon), and you.
- Write your code in **`Drafts/Air/`**, not in `Source/`. Unreal compiles everything in `Source/`, so unfinished files there would break the others' builds.
  The lead moves it to `Source/Gunship/Air/`: write the includes as `#include "Air/Name.h"`.
- Apart from that write only `Docs/AIR_HOOKS.md`. Do not edit any other file: several are being changed right now and are not committed.
- Do **not** compile, start Unreal or use git. The PC has 16 GB of memory and another agent is compiling on it. The lead compiles and tests for you and
  brings back the errors. So check every engine call against the headers in `C:/Program Files/Epic Games/UE_5.9/Engine/Source`; never guess a signature.
- The GitHub repository is public. No copied assets, names or text from other games, and nothing personal.

## How it fits in
Follow all rules in `Docs/PLAN.md` (shared numbers, `Shared/` only, models in code with `LowPoly`, `Heat::Set` on hot parts, 60 fps on an RTX 3050).
`Docs/GROUND_HOOKS.md` shows a pattern that works: a world subsystem that sleeps until a console variable chooses the role, then sets everything up, so the
game mode needs no change. Use `Gunship.Air` (0 off, 1 helicopter, 2 jet) and the switches `-Helicopter` and `-Jet`.

Things to look at before you design:
- `Hub->Plane` (`APlaneBase`) is used by the mission, missiles, sound, sky and HUD. `UGunshipHub::IsOnFoot` is true for every player pawn that is not an
  `APlaneBase`. Decide what your pawns are, and say in the hooks file what has to change so that the gunner's display and the camera look are not on top of yours.
- `Units/PickupUnit` is the pick-up helicopter. It cannot be shot down on purpose; leave it as it is. `Units/UnitModels` has its model.
- `Units/UnitForce` makes and counts units, and applies `OnBlast`. `Mission/MissionDirector` makes the waves and counts kills and score.
  Enemy aircraft need a place in both: describe it as hooks, with exact code.
- `Plane/GunshipShells` shows how shells fly and hit. A blast is a sphere, so think about how the gunship's guns hit something in the air.
- The gunship circles at about 1000 m height and 1300 m from the middle. The town is about 1.6 km wide: a jet needs room to turn, and a soft border that
  leads back instead of an invisible wall.
- Hot engines, exhaust and flares must be clearly hot in the thermal camera.

## Tests the lead can run
Add `-AirBot`: the player's aircraft flies, aims and shoots by itself. Log with `LogGunship` what matters (role, take-off, hits, kills, losses).

## When you are done with a part
Write `Docs/AIR_HOOKS.md`: what exists, the keys, the exact code for every change needed outside your folder, what is untested. Its first line is the status:
`STATUS: WORKING`, or `STATUS: READY helicopter` (naming the finished parts) when `Drafts/Air/` is complete enough to compile. The lead watches that line,
and writes compile errors and test results to `Docs/AIR_RESULTS.md` for you.
