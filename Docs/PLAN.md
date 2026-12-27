# GUNSHIP: who builds what

First person: the player is the gunner of a gunship at night (or by day) and sees through the sensor camera. The plane circles a real town
made low poly (Unturned-like: flat colours, chunky shapes) while a friendly squad crosses it on foot to a pick-up. Three guns: 25, 40, 105 mm.
The classic gunship mission feel, with our own names, words, sounds and symbols: nothing taken from another game.
Single player now. A second player on the ground comes later, so: gameplay finds the plane and units through the hub, never through
GetPlayerController(0) or GetPlayerPawn(0) (UI and Look may), and game state changes only where the server would make them. Do not write networking yet.

## Rules for every agent
1. Write only in your own folder(s). Read anything. Need a change in Shared/, Build.cs, uproject or Config/? Say so in your final reply.
2. Do NOT build, start Unreal or use git. The PC has little free memory, the lead compiles. So check every engine call against the real headers in
   `C:/Program Files/Epic Games/UE_5.9/Engine/Source` before using it. Never guess a signature. The code must compile the first time.
3. Systems talk only through `Shared/` (hub, bases). Never include another folder's headers (exception: anyone may use Audio/GameAudio.h).
4. Models are made in code with `Shared/LowPoly.h`. M_LowPoly shows vertex colours. No textures needed.
5. Hot things call `Heat::Set`. Ground, houses and trees are not hot.
6. The world is in cm. +X is north, +Y is east, so yaw is a compass heading. The town's middle is at 0,0 and its ground is near Z 0.
7. 60 fps on an RTX 3050 at 1080p. The plane is about 1.5 km away, so draw calls and shadows matter, detail does not.
8. Unbind hub delegates by using AddUObject / AddWeakLambda. Every pointer from the hub can be null. Log with LogGunship ("Gunship.h").
9. Unreal naming, tabs, short comments that say why. No file-scope `using namespace`; unity builds are on, so give file-local helpers distinctive names. Include what you use.
10. Small and working beats large and broken. The user wants this quickly. Final reply: under 200 words, what exists, what is untested, what you need from others.

## Classes the game mode spawns by name (the names are fixed, no constructor arguments)
Order: APlaceWorld (then LoadPlace), ASkyRig, AEffects, ASoundDirector, AUnitForce, AGunshipPawn (possessed by the player). It uses
`StaticLoadClass(AActor::StaticClass(), nullptr, TEXT("/Script/Gunship.PlaceWorld"))`. Place, Plane and Force put themselves in the hub in BeginPlay.

| Folder | Holds |
|---|---|
| World/, Tools/Places/, Content/Places/ | APlaceWorld: terrain, houses that can be destroyed, roads, water, trees, paths. Node script that downloads real places |
| Plane/ | AGunshipPawn: orbit, sensor camera, guns, shells, flares, input |
| Units/ | AUnitForce, soldiers, vehicles, helicopter, ground to air missiles |
| Mission/, UI/ | AGunshipGameMode, player controller, mission script, HUD, menu, pause, end screen |
| Look/, Tools/Look/ | Materials (python), ASkyRig (light, fog, vision modes), AEffects (explosions, smoke, tracers) |
| Audio/, Tools/Sound/, SoundSource/, Docs/RADIO.md | Sounds, voices, ASoundDirector |

## Numbers everybody shares
- Orbit: radius about 1300 m, height about 1000 m, about 55 m/s. Camera on the left side, looks at the middle.
- Blast (damage / radius): 25 mm 40 / 3 m, 40 mm 160 / 9 m, 105 mm 1000 / 28 m. Ground rifle fire never uses Explode; rockets 80 / 5 m.
- Health: soldier 30, technical and truck 150, armor 500, house by size 300 to 3000. A direct 25 mm hit kills a soldier.
- Heat: people 0.8, running engines 0.95, wrecks 0.6 cooling down, explosions 1.
- Friendly soldiers wear an infrared strobe: a glow part that blinks once a second, with heat 1 while it is on.

## Keys
Mouse aims, left button fires, 1 2 3 or wheel choose the gun, right button toggles zoom, V next vision mode (N night, T thermal), F flares, Esc or P pause.

## Command line, for tests
`-Place=<id>`, `-Day`, `-Night`, `-AutoStart` (skip the menu), `-Vision=0..3`, `-AutoFire` (the plane shoots at living hostiles by itself),
`-Tour=<name>` (Mission: during the mission take a screenshot every 10 s to Saved/Tour/<name>_NN.png, quit after 12).
`-PadScript="5:RX=0.5,6:RX=0,7:A=1,7.1:A=0,8:SHOT=1,9:QUIT=1"` plays an Xbox controller by itself, `-PadName=<name>` names its pictures. See Mission/PadScript.inl.
