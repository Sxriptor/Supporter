# Places

Each file in `Content/Places` is a town, `index.json` is the list for the menu. Add any real place with one line (needs Node 18 or newer and the internet):

    node Tools/Places/fetch_place.js --id reykjavik --name "Reykjavik, Iceland" --lat 64.146 --lon -21.93 --biome snow

- `--id`: small letters, digits and `_`. It is also the name for `-Place=<id>`. The same id again replaces the place.
- `--biome`: `desert`, `snow`, `jungle` or `temperate`. Sets colours, roofs and trees.
- `--size 1600`: metres across for the town, 600 to 3000. More houses take longer to load.
- `--exact`: keep the middle where you said. Without it the middle moves to the busiest square, at most 700 m away.

Look first whether https://www.openstreetmap.org shows the houses there: some towns only have roads. 1000 to 5000 houses are good.
Answers from the map servers are kept in `Tools/Places/cache` (not in git), so running the same line again is quick and asks nobody.

`node Tools/Places/make_place.js [seed]` makes the invented place, `outpost`.

Heights: Terrain Tiles on AWS (Mapzen and its sources). Houses, roads and water: **Map data (c) OpenStreetMap contributors**, licence ODbL.
The game has to show that line somewhere, for example in the menu or the credits.
