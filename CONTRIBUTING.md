# Add something

Everybody is welcome, and small changes are as good as big ones. For something big, open an issue first so two people do not
build the same thing. Not a programmer? Ideas and bug reports help too: open an issue.

## How

1. Fork the repo, install [Git LFS](https://git-lfs.com) and clone your fork. The [README](README.md) has the setup.
2. Make a branch: `git checkout -b my-change`
3. Make the change, run `.\build.ps1`, then play it with `.\play.ps1`.
4. Push the branch and open a pull request. Say what it does and how you tried it. A screenshot helps.

## Easy places to start

- **A new town**: one command, see [Docs/PLACES.md](Docs/PLACES.md).
- **A sound**: most effects are made in code in `Tools/Sound/sfx.js`, casings and loading are cut from recordings by `Tools/Sound/recorded.js`, voices by `Tools/Sound/radio.js`.
- **A vehicle or a prop**: models are made in code with `Shared/LowPoly.h`. Look at `Units/UnitModels.cpp`.

## Where things are

Everything below is in `Source/Gunship`.

| Folder | Holds |
|---|---|
| `World` | Terrain, houses, roads, water, trees |
| `Plane` | The plane, camera, guns, flares, input |
| `Units` | Soldiers, vehicles, helicopter, missiles |
| `Mission` | Game mode and mission script |
| `UI` | HUD and menus |
| `Look` | Sky, light, vision modes, explosions |
| `Audio` | Sounds and radio |
| `Shared` | What the other folders use to talk to each other |

[Docs/PLAN.md](Docs/PLAN.md) has the design and the shared numbers. Its "Rules for every agent" were written for the AI agents that
made the first version, so ignore the ones about not building and not using git.

## Good to know

- Folders talk through `Shared`, not by including each other's headers. `Audio/GameAudio.h` is the exception.
- Keep it low poly and fast. The goal is 60 fps on an RTX 3050 at 1080p.
- `.uasset` files cannot be merged. If you change one, say so in the pull request.
- Only add things you made or are allowed to share, and say where they came from. Nothing taken from another game.
- Never commit passwords or API keys.
- What you add to the code is shared under the [MIT licence](LICENSE).

## Quick tests

`.\play.ps1 -AutoStart -Place=outpost -Night` skips the menu. The other switches are at the end of [Docs/PLAN.md](Docs/PLAN.md).
