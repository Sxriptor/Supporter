# Gunship

[Draft voice recordings and aircraft notification lookup](Docs/VOICE-MAP.md)

A low poly gunship game made with Unreal Engine 5.9. You are the gunner of a plane circling a real town, and you look down through
its sensor camera while a friendly squad crosses the town on foot. Keep them alive until the pick-up.

This is an open project. It has been made a million times, but if you want to add something, go for it:
new places, guns, vehicles, sounds, missions, fixes, anything. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Run it

You need:

- Windows with a DirectX 12 graphics card
- Unreal Engine 5.9, from the Epic Games Launcher
- Visual Studio with the "Game development with C++" workload
- [Git LFS](https://git-lfs.com). Without it you get tiny placeholder files instead of the sounds and materials

Then, in PowerShell:

```powershell
git lfs install
git clone https://github.com/Sxriptor/Supporter.git
cd Supporter
.\build.ps1
.\play.ps1
```

Close the Unreal editor before you build. If Unreal is not in `C:\Program Files\Epic Games\UE_5.9`, change that path in
`build.ps1`, `play.ps1` and `Tools/tour.ps1`. If you already cloned without Git LFS, run `git lfs install` and then `git lfs pull`.

## Keys

| Key | Does |
|---|---|
| Mouse | Aim |
| Left button | Fire |
| Right button | Zoom |
| 1, 2, 3 or wheel | Choose the gun: 25, 40 or 105 mm |
| V | Next vision mode |
| N / T | Night vision / thermal |
| F | Flares |
| M | Marks |
| Esc or P | Pause |

### Xbox controller

Plug it in and use it, also in the menu: stick or D-pad to choose, A to press, B to go back. The hints on the screen follow what you touched last.
STICK SPEED is in the settings. Typing an address still needs the keyboard.

| | Gunner | Squad | Helicopter | Jet | Van | Boat |
|---|---|---|---|---|---|---|
| Left stick | | walk, click to run | tilt | roll and pull | steer | steer |
| Right stick | aim | look | up and down, pedals | throttle, rudder | look, click for behind | aim |
| RT / LT | fire / zoom | fire / aim | gun / rockets | gun / rockets | gas / brake | gas / brake |
| RB | next gun | mark a target | | afterburner | inside, outside | fire |
| LB | last gun | choose the gunship's gun | hold: right stick looks round | hold: right stick looks round | | |
| A | night vision | jump | hover hold | missile | handbrake | boost |
| B | flares | crouch | flares | flares | hold: leave the van | |
| X | thermal | reload | next vision mode | next vision mode | headlights | searchlight |
| Y | next vision mode | swap weapon | outside view | outside view | map | |
| D-pad up | | night vision | | | night vision | night vision |
| View | | | show the keys | show the keys | show the keys | show the keys |

For everybody: Menu pauses, D-pad down is marks, D-pad left and right the helmet camera.

## Roles

ROLE in the menu decides who you are in the same mission. The menu's CONTROLS page always shows the keys of the chosen role.

| Role | You |
|---|---|
| Gunner | aim the three guns of the gunship |
| Helicopter | fly low over the squad with a gun and rockets |
| Jet | make fast passes with a gun, rockets and a heat-seeking missile |
| Squad | are one of the soldiers, and mark targets for the gunship. If you die you go on as the next one |
| Boat | drive a dinghy, wherever the map has water. See RIVER RUN below |

WINGMAN gives you a helicopter or jet flown by the computer. The enemy has some too.

Friendly soldiers wear a strobe that blinks once a second. If it blinks, do not shoot it.

## Play with friends

Up to four players over the same squad, each as gunner, helicopter, jet or a soldier of the squad, in any mix. Choose your role before you join. If one of you is shot down, the mission is lost.
Everybody needs the same version of the game.

The host:

1. On the router, forwards **UDP port 7777** to their PC. The game shows the address of the PC under PLAY ONLINE.
2. Lets the game through the Windows firewall when it asks.
3. Chooses PLAY ONLINE, HOST A GAME, then goes back, picks a place and presses PLAY. Friends can come in before or during a mission.
4. Gives friends their public IP address. Only give it to people you trust, and remove the forward when you no longer play.

The others choose PLAY ONLINE, type or paste that address and press Enter. In the same house they use the address of the PC instead.

To try it on one PC: `Tools\net.ps1 -HostArgs '-Place=outpost -Day -AutoFire' -GuestArgs '-AutoFire'`.

## Missions and extras

- MISSION in the menu: ESCORT (hold each checkpoint), EYES AHEAD (scout the marked places first), DEAD AIR (guard the radio team while it
  sends), AIR OPS (a task of its own for gunship, helicopter and jet). For pilots: ONE SEAT LEFT (helicopter: seven people to rescue, four seats,
  you choose who goes first) and LAST LIGHT (jet: photograph two of three strips before the sun is down).
  With the role SQUAD the same choice is WRONG TURN: drive a radio van out of town, on foot if you lose it. Online up to three friends with the
  role SQUAD ride along: window, back doors, roof hatch.
- ROLE: BOAT has one mission, RIVER RUN: drive an armed dinghy, fish four crates out of the water and bring them home, with patrol boats and
  riflemen on the banks against you. It works on every map with a river, a lake or the sea, your own address too. Without enough water you get
  the gunship and are told so. Alone only for now. W S gas and brake, A D steer, Shift boost, mouse and left button aim and fire, C look back,
  L searchlight, N night vision. Bridges lie flat on the water: the boat hops over them.
- ENEMIES: MILITARY or ZOMBIES, always at night. Towns with water have patrol boats.
- `[` and `]` open the helmet camera of a squad man on the left or right. The same key closes it.

## Play at your own address

Choose PLAY AT YOUR ADDRESS in the menu, type street, town and country, press Enter. The game gets the streets and houses around it from
OpenStreetMap and the hills from elevation tiles, builds the town in under a minute and puts a mission with its own name into your streets.
Houses stand where real ones are but do not look like them. Fields and woods are where the map has them. The game makes no houses up: where nobody has drawn them on
OpenStreetMap yet, there are none.

- The address is sent to OpenStreetMap's search (Nominatim), and its position to a public map server (Overpass) and to the elevation tiles on AWS.
- The address is not saved. The finished town is, in `%LOCALAPPDATA%\Gunship\Places`, not in the folder of the game: you can give the game to
  friends without giving them your street. The same page in the menu deletes these towns.
- Friends who join a game you host there get the town from you while they load, street names included.

## Add a real town

With Node 18 or newer, one line adds almost any place on Earth:

```powershell
node Tools/Places/fetch_place.js --id reykjavik --name "Reykjavik, Iceland" --lat 64.146 --lon -21.93 --biome snow
.\play.ps1 -Place=reykjavik
```

More in [Docs/PLACES.md](Docs/PLACES.md).

## Licence

The code is under the [MIT licence](LICENSE). Two things in this repo are not covered by it:

- **Map data** in `Content/Places`: Map data (c) [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), under the
  [ODbL](https://opendatacommons.org/licenses/odbl/). Heights come from Terrain Tiles on AWS (Mapzen and its sources).
  `outpost` is invented and does not use map data.
- **Voices, casings and loading sounds**: the recordings in `Tools/Sound/Voices` and `Tools/Sound/Recorded` and the `vo_`, `case_`,
  `clip_` and `reload_` sounds made from them were generated with ElevenLabs, and its terms apply to them.

Unreal Engine is not part of this repo and has its own licence from Epic Games.
