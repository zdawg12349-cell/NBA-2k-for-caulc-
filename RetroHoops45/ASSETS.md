# RETRO HOOPS 45: assets

Every asset in the game is original: no NBA names, logos, players, arenas or artwork. Assets come from one of two places:

- **Text assets** in `assets/` (teams, names, animation clips, fonts). `tools/asset_converter.py` compiles them into C headers in `src/generated/`.
- **Procedural assets** built in code at start-up (player, referee, hoop, ball and arena meshes, the court texture, team emblems, the crowd).

The `.tns` needs no files besides itself: everything is compiled in or generated at run time.

## Regenerating

```bash
make assets
```

This runs `python3 tools/asset_converter.py`. It uses only the Python standard library. The generated headers are committed, so building does not need Python. Running `make assets` on the committed sources reproduces the committed headers byte for byte (checked with `git status` after a run: no changes).

| Source | Generated header | Contents |
|---|---|---|
| `assets/teams/teams.csv` | `src/generated/teams_data.h` | 45 teams |
| `assets/teams/names.txt` | `src/generated/names_data.h` | first and last name pools |
| `assets/animations/clips.txt` | `src/generated/anim_data.h` | 65 keyframed clips, events, bone masks |
| `assets/fonts/fonts.txt` | `src/generated/font_data.h` | 2 bitmap fonts (`small` 5×7, `big` 7×10) |

Do not edit `src/generated/*.h` by hand: the next `make assets` overwrites them.

The converter also has a screenshot helper: `tools/asset_converter.py ppm2png in.ppm out.png` turns the host build's PPM frame dumps into PNG files (this is how `docs/screenshots/` was made).

## `assets/teams/teams.csv`

One line per team; lines starting with `#` are comments. The first data line is the header:

```
abbr,city,name,primary,secondary,accent,style,emblem,level,off,def,wood
CAK,SUGAR BAY,CAKERS,FF5FA8,5A3214,FFF1C9,SLASH,CAKE,84,4,1,1
```

| Column | Meaning |
|---|---|
| `abbr` | 3-letter scoreboard code |
| `city`, `name` | city and nickname (upper case; the font has no lower case) |
| `primary`, `secondary`, `accent` | uniform and court colours, `RRGGBB` (converted to RGB565) |
| `style` | play style: `BALANCED`, `THREE`, `POWER`, `PACE`, `DEFENSE`, `SLASH`. It shapes the attribute spread of the roster and the AI's shot and pace choices |
| `emblem` | emblem shape: `CAKE RING STAR SHIELD DIAMOND BOLT CROWN FLAME WAVE PEAK ANCHOR WINGS CHEVRON SUN HEX CLAW MOON GEAR ARROW` |
| `level` | talent level 0–100; drives player ratings and so team overall |
| `off`, `def` | offensive / defensive tilt, −10..+10 |
| `wood` | court stain: 0 light maple, 1 honey, 2 dark walnut |

The game expects exactly 45 teams, with the Cakers first (`teams::CAKERS = 0`).

## `assets/teams/names.txt`

Two whitespace-separated word lists after the `@first` and `@last` markers. `src/teams/roster.cpp` builds the 360 league players (45 teams × 8) by combining one first and one last name deterministically per team and slot, with no duplicates in the league. The same seed always produces the same league; the 15 attributes, heights, ages, numbers, skin tones and hair colours come from the team's level, style and the roster slot.

LEBON is not in these files or in the generated league. He is added only to the Quick Play Cakers when a match starts (`src/gameplay/match.cpp`).

## `assets/animations/clips.txt`

Keyframe clips for the 15-bone skeleton (`src/animation/skeleton.h`). The format is described at the top of the file:

```
@clip NAME seconds flags        flags: loop | once, optional upper | arms (bone mask)
k T joint=pitch[,yaw[,roll]] ... root=x,y,z     T = normalised time 0..1
k T mirror=N                    key N of this clip mirrored left<->right (cycles)
k T copy=N                      repeat key N
e T EVENT                       release contact bounce plant land hang cross step
```

- Angles are degrees; the root offset is centimetres.
- Joints a key does not list stay at the bind pose.
- Keys are stored as signed bytes (rotations in steps of the converter's unit, root in cm).
- At run time `anim::sampleClip` interpolates between keys with Catmull-Rom curves in fixed point.

Events drive gameplay: a jump shot's `release` is when the ball leaves the hands, a steal's `contact` is when the reach can touch the ball, a crossover's `bounce` and `cross` place the ball, `land` ends airborne actions. The `animation` test suite checks every clip (valid duration, events in range and in order, finite poses, seamless loops, mirror symmetry).

The clip list in this file must match the `ClipId` order the code uses (`CLIP_IDLE` … `CLIP_REF_TOSS`), because the converter emits them in file order.

## `assets/fonts/fonts.txt`

Bitmap fonts drawn as text:

```
@font <name> <width> <height>
:<char>          then <height> rows of <width> characters, '#' = pixel
:SP              space
:#N              character code N
```

## Procedural assets

These are built in code at start-up, so they cost no file space. The memory each uses is measured by `rh45_host bench` and reported in `PERFORMANCE.md`.

| Asset | Source | Notes |
|---|---|---|
| Player and referee meshes | `src/entities/player_model.cpp` | Low-poly skinned characters (one bone per vertex). Body proportions follow each player's height; a reduced-detail mesh is used at distance. Uniform colours, numbers, skin tones and hair colours come from the team and roster data. |
| Hoops, net and ball | `src/entities/hoop.cpp` | Stanchion, backboard, rim, the drawn 60-node Verlet net, and the ball with seams. |
| Arena | `src/entities/stadium.cpp` | Stands, courtside furniture, scorer's table, LED boards. The amount of detail depends on the LOW / MED / HIGH graphics setting. |
| Court texture | `src/entities/stadium.cpp` (`buildCourtTexture`) | Generated per game: wood stain and planks, lines, the home team's paint colours and centre emblem. |
| Crowd | `src/entities/stadium.cpp` | 1,336 (LOW) to 3,600 (HIGH) spectators drawn as small sprites with cheap reaction animations; a few fans wear the away colours. |
| Team emblems | `src/teams/teams.cpp` (`emblemSample`) | 19 vector shapes rasterised for the menus (`ui::emblem`) and the centre court. |

`assets/models/` and `assets/textures/` contain only a README that points here. No model or texture files are loaded at run time.

## Size budget

Arena + crowd stays under the 1 MB limit at every quality (measured, see `PERFORMANCE.md`):

| Quality | Arena meshes + court texture + crowd |
|---|---|
| LOW | 783,488 B (0.75 MB) |
| MED | 788,048 B (0.75 MB) |
| HIGH | 788,048 B (0.75 MB) |

The `memory` test suite fails if this ever reaches 1 MB.
