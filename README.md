# Gunship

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

Friendly soldiers wear a strobe that blinks once a second. If it blinks, do not shoot it.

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
- **Radio voices**: the recordings in `Tools/Sound/Voices` and the `vo_` sounds made from them were generated with ElevenLabs,
  and its terms apply to them.

Unreal Engine is not part of this repo and has its own licence from Epic Games.
