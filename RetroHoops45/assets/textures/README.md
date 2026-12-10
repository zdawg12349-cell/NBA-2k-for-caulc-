# assets/textures

This folder holds no texture files: the only texture, the court floor, is generated for each game by `buildCourtTexture` in `src/entities/stadium.cpp`. It combines the wood stain, the lines, the home team's paint colours and its centre-court emblem from `src/teams/teams.cpp`. Everything else is flat-shaded polygons with per-material colour ramps.

See `ASSETS.md` for the details and the memory budget.
