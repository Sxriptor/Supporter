# Handoff: playing on the ground

For whoever builds the first-person squad member. Read PLAN.md first (rules, units, hub). State on 2026-12-26: the plane side is playable
from start to finish in automatic tests. Nothing on the ground is playable and nothing is networked.

## Where to work
- Put new code in its own folder, `Source/Gunship/Ground/`. The other folders belong to the plane side: agree on changes to them, and to
  Shared/, Config/, Build.cs and the uproject, before making them.
- One compile at a time (`build.ps1`, both sides share the binaries), and none while a game or the editor from this project is open. The PC has 16 GB.

## What is there to use
- `UGunshipHub::Get(this)`: Place, Plane, Force, mission state, events. All pointers can be null.
- `Hub->Place`: GroundZ, FindPath, IsOpen, FindOpenPoint, FindRoadPoint. Ground and houses have exact collision (BlockAll).
- `Hub->Force`: units by team. `Hub->Explode(FBlast)` hurts units and houses.
- `Heat::Set` makes a thing visible in thermal: people 0.8.
- `LowPoly.h`: models in code with vertex colours.

## What will bite
- `Mission/GunshipGameMode` always gives the player the plane. A choice of role goes there and in `UI/SGunshipMenu`.
- The pawn has to count as a squad member: the AI, the HUD, the loss rule and the pick-up only know `AUnitBase` from `Force->GetUnits`.
  A character cannot also be an AUnitBase, so either let the player drive a unit or add a stand-in unit that follows the pawn.
- Bullets from the ground are dice rolls in `Units/UnitForce`, not traces. Units have one box that blocks ECC_Visibility only, so a character walks through them.
- Soldiers are drawn about 1.25 times too big, to be seen from the plane. Houses are solid blocks, doors and windows are painted on.
- Trees and parked cars have no collision. Roads are only drawn: the ground under them is what blocks.
- `Look/SkyRig` sets shadows for a camera 1 to 2.5 km up, and the thermal, night and TV pictures are full-screen effects on every camera.
- `Audio/SoundDirector` mixes for a listener in the plane: ground sounds are quiet, 2D and late.
- Without a player gunner the plane needs an AI. `-AutoFire` in `Plane/GunshipPawn.cpp` (AutoAim, PickAutoTarget) is a start.
- The guns only fire in phase Playing.

## Testing
`Tools/tour.ps1 -Runs 'name|-Place=paraty -Day -AutoStart -AutoFire -TourEvery=4'` plays offscreen and leaves pictures and a log in Saved/Tour.
Also: -TourSpeed=5, -TourVisions.
