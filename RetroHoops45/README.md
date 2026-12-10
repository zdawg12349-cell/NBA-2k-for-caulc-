# RETRO HOOPS 45

RETRO HOOPS 45 is a late-90s-style low-poly 3D basketball game for the **TI-Nspire CX II** (the regular, non-CAS model). It runs as an Ndless program (`dist/RetroHoops45.tns`).

Everything in it is original: 45 fictional teams, procedural players and arenas, a bitmap font and hand-keyed animations. It uses no real league, team, player or brand names.

![Title](docs/screenshots/01_title.png) ![Gameplay](docs/screenshots/04_gameplay_broadcast.png)

![Shot meter](docs/screenshots/05_shot_meter.png) ![Franchise hub](docs/screenshots/15_franchise_hub.png)

Gameplay video (2 min 10 s, CPU vs CPU, broadcast camera with HUD): [docs/video/RetroHoops45_gameplay.mp4](docs/video/RetroHoops45_gameplay.mp4). It was rendered by the host tool from the game code, not captured on a calculator.

## Status: what is verified and what is not

| Item | Status |
|---|---|
| Device build (`make release`) | **Builds**: `dist/RetroHoops45.tns` is 231,005 bytes; the program needs 1,089,444 bytes to load (per genzehn). `make debug` and `make desktop` (SDL2) also build. |
| Host test suite (`make test`) | **59 tests, 6,140 checks, 0 failures** (Linux x86-64): rules, shooting, rebounding, physics, net, animation, memory, Lebon, franchise, saves. |
| Desktop/host benchmark | Measured; see [PERFORMANCE.md](PERFORMANCE.md). |
| **Frame rate on a real CX II** | **UNTESTED.** No calculator or emulator was available while this was built. Turn on Settings → FPS COUNTER to read the real number on your calculator. |
| Running on a real CX II | **UNTESTED** for the same reason. It was written against the official Ndless SDK API and has only been built and run on the host. |

## Features

**Real 3D**
- Software rasterizer with integer inner loops: perspective, a 16-bit depth buffer, flat-shaded low-poly meshes, a mipmapped court texture, blob shadows and glass backboards.
- Full 3D arena with stands, courtside furniture, LED boards and an animated crowd (up to 3,600 spectators). Arena plus crowd memory is 0.75 MB.

**Player indicator**
- A glowing ring on the floor around the ball handler's feet (gold) and around the player you control when someone else has the ball (cyan), with a chevron showing which way the player faces.

![Player ring](docs/screenshots/23_player_ring.png)

**Ball physics**
- Gravity, quadratic air drag and Magnus lift from spin.
- Impulse contacts with restitution and spin-coupled friction against the floor, the torus rims, the backboards, the supports and the walls.
- 60 Hz game tick with 4 physics sub-steps.

**Net and scoring**
- A basket counts only when the ball physically passes down through the ring.
- The net is a real-time soft body, not a canned animation: 84 knots and 156 elastic rope cords in a real net's diamond pattern, hanging under gravity. It catches the ball, pops and sways for about 2 s after a swish, and jumps when the rim is hit. The solver is fixed point (integer-only inner loops for the calculator's FPU-less CPU) and sleeps when the net is still.
- Breakaway rims: a dunk bends the rim down; it snaps back and rings, and the net whips with it.
- Close-up clip: [docs/video/RetroHoops45_net_closeup.mp4](docs/video/RetroHoops45_net_closeup.mp4) (swish, rim-in, front-rim miss, slam; real time, then 1/3 speed).

![Net soft body](docs/screenshots/24_net_swish.png)

**Game modes**
- **Full 5v5**, with 8-player rosters and substitutions (manual or automatic).
- **Quick Play:**
  - Any 2 of the 45 teams, home or away (or watch CPU vs CPU).
  - Uniforms and difficulty (EASY / NORMAL / HARD).
  - Quarter length 1/2/3/4/5/6/8/10/12 minutes, or custom 1–20.
- **Franchise:**
  - 45 teams, deterministic double round-robin with byes, 88 games per team.
  - Standings with home/away records and streaks; team stats, player stats and league leaders.
  - Rosters and lineups (pick two to swap, or auto lineup), in-season and off-season progression, fatigue that carries between games.
  - Top-16 playoffs in best-of-3 series, a champion, then the next season.
  - Every franchise game uses **4-minute quarters and exactly 45 s halftime**.
  - Autosave after every game day, with versioned A/B save slots and CRC checks.

**Basketball rules**
- 2s, 3s, free throws, jump balls, game clock and shot clock (24 s, reset to 14 after an offensive board).
- Personal and team fouls, the bonus, foul-outs and and-ones.
- Travel, double dribble, backcourt, 3 seconds, goaltending, 5-second inbounds, free-throw lane violations and out of bounds.
- Halftime, 2-minute overtimes, game-winners and buzzer beaters.

**Shooting**
- Hold-and-release meter with a **GREEN window**. A green release is a guaranteed make unless the shot is legally blocked.
- The green window's size depends on the shooter's skill, the contest, energy, distance and difficulty.
- Outside green, the make chance depends on attributes, distance, shot type, timing, contest, stamina and movement.

**Ball handling**
- Crossover, between the legs, behind the back, spin, hesitation and step-back.
- Pass types (chosen automatically): chest, bounce, overhead, quick and lob. Passes aim where you push.
- Interceptions, deflections, alley-oops, layups and dunks.

**Defense**
- Steals, blocks, contests, box-outs (AI and human, with a real physical seal) and defensive switching.
- Intentional fouls (called 93% of the time when contact is made).
- Fouls come from body contact (charges, blocks, reach-ins, pushes); referees do not call fouls at random. Players can stumble and fall.

**Presentation**
- 3D referees with signals and 15-bone animated players with per-player variation.
- Cameras: broadcast, follow, basket, free throw and instant replay.
- Bottom HUD scoreboard, notifications, box scores and a player of the game.

**LEBON**
- A secret extra player who appears **only on the Cakers in Quick Play**. Every shot he releases goes in, including free throws, and he cannot be blocked.
- The ball still flies and drops through the hoop through the normal physics.
- He never appears in Franchise. The save loader rejects any franchise file that contains him.

## Documentation

| File | Contents |
|---|---|
| [INSTALL.md](INSTALL.md) | Installing Ndless and the game, including from a **Chromebook**; building from source |
| [CONTROLS.md](CONTROLS.md) | Full control reference and remapping |
| [PERFORMANCE.md](PERFORMANCE.md) | Desktop benchmark (measured), device FPS (UNTESTED), memory report |
| [DESIGN.md](DESIGN.md) | Engine, gameplay, AI, rules, franchise and save-file design |
| [ASSETS.md](ASSETS.md) | Every asset, its format, and how to regenerate it |
| [KNOWN_LIMITATIONS.md](KNOWN_LIMITATIONS.md) | Known limitations, stated plainly |
| [docs/screenshots](docs/screenshots) | 22 screenshots taken from the real game code on the host |

## Quick start

1. Install Ndless on the calculator (see [INSTALL.md](INSTALL.md)).
2. Copy `dist/RetroHoops45.tns` to any folder on the calculator.
3. Open it from the calculator's document browser.

Controls in short:
- **Move:** touchpad, or `8 4 6 2` (`7 9 1 3` for diagonals).
- **Shoot / block:** `ctrl`. **Pass / steal:** `shift`. **Sprint:** `tab`.
- **Dribble move / switch player:** `var`. **Lob:** `del`. **Intentional foul:** `=`.
- **Camera:** `doc`. **Pause:** `esc`.

All action keys can be remapped in game; `esc` always pauses.

## Building

Commands:
- `make` (or `make release`): device build, `dist/RetroHoops45.tns`. Needs the Ndless SDK; run `tools/setup_ndless_sdk.sh` to set it up.
- `make debug`: `dist/RetroHoops45_debug.tns` with the FPS overlay forced on.
- `make test`: host test suite.
- `make host`: `build/host/rh45_host` (benchmark, screenshots, scripted app runs).
- `make desktop`: playable SDL2 desktop build. Needs `libsdl2-dev`.
- `make assets`: regenerate `src/generated/*.h` from `assets/`.
- `make zip`: source archive, `dist/RetroHoops45_source.zip`.

## Project layout

```
src/engine      math (fixed/float), software rasterizer, renderer, camera, font
src/entities    arena + crowd, hoops/backboards, procedural player model
src/animation   skeleton (15 bones) and clip animator
src/gameplay    match engine: physics, net, players, ball control, shooting,
                AI, rules/referees, scene/cameras, replay
src/teams       45 teams, uniforms, emblems, 8-player rosters, LEBON
src/system      save files (A/B slots + CRC), settings, franchise
src/interface   menus, HUD, Quick Play, franchise screens
src/platform    Ndless display/input/timer + host (Linux/SDL) back-ends
src/generated   headers generated from assets/ by tools/asset_converter.py
assets/         editable sources: teams, names, animation clips, fonts
tests/          host test suite + host_runner (bench / screenshots)
tools/          asset_converter.py, Ndless SDK setup script
dist/           RetroHoops45.tns (and the source zip after `make zip`)
```

## Credits and license notes

All code, art, names, logos, fonts and animation data in this project are original. The game is built with the official Ndless SDK (<https://github.com/ndless-nspire/Ndless>). TI-Nspire is a trademark of Texas Instruments; this project is not affiliated with or endorsed by Texas Instruments.
