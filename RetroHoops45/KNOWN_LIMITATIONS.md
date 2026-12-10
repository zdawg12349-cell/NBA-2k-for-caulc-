# RETRO HOOPS 45: known limitations

Each item below was checked against the code or a test run. Nothing here is hidden elsewhere in the docs.

## Not tested on a real calculator

- **No TI-Nspire CX II was available.** The `.tns` was built with the Ndless SDK and the Zehn packer, and it builds without errors. It has **not** been run on hardware or on an emulator (emulators need TI's boot and OS images, which are not redistributable).
- **Device FPS is UNTESTED.** Every timing in `PERFORMANCE.md` is from a desktop PC, which is far faster than the calculator's ARM9. The game shows an FPS counter (Settings → FPS COUNTER) so it can be measured on the device. `PERFORMANCE.md` explains how.
- These device-only paths are written against the documented Ndless API and hardware, but are unverified on a real unit:
  - keypad and touchpad mapping (`isKeyPressed`, `touchpad_scan`);
  - the LCD blit (`lcd_init`, `lcd_blit`);
  - the frame timer (SP804 timer at `0x900D0020`, checked against the RTC; it falls back to the RTC if the timer does not tick);
  - save files next to the `.tns`.
- If the game turns out slow on the device, it slows down rather than skipping simulation steps (at most 4 ticks per frame). LOW graphics uses shorter stands, 1,336 spectators instead of 3,204 and draws only half of them each frame. See `PERFORMANCE.md`.

## Build

- The shipped `.tns` was built in the setup script's **`ubuntu` mode**: Ubuntu's `arm-none-eabi-gcc` 13.2.1 with a newlib `libc.a` prepared to match the official configuration (no newlib malloc/abort). It was not built with the toolchain that the official Ndless `build_toolchain.sh` compiles. `tools/setup_ndless_sdk.sh official` builds that toolchain instead (slow; not used for the shipped file). See `INSTALL.md` → *Build from source*.

## Gameplay

- **Simulated franchise games use a possession model, not the 3D engine.** Games your team plays always run on the full engine, the same one as Quick Play. The other 21–22 games of each franchise day are simulated statistically, possession by possession, from the same player ratings, energy and team styles, because running the full engine 21 times a day would be far too slow: one full-engine game takes about 0.9 s of CPU on the desktop test machine, and the calculator is many times slower. "SIM GAME" for your own game uses the same model. The `franchise` tests check that its box scores add up.
- **Scores are lower than an NBA box score** because franchise games are 16 minutes long (4-minute quarters, as required). Simulated games average about 38 points per team.
- **Quitting a franchise game in progress** leaves it unplayed. The confirmation screen says so. You can play it again or sim it from the hub.
- **Quick Play games with LEBON are usually blowouts.** He makes every shot he releases, by design.
- **The camera key cycles broadcast → follow → basket.** The free-throw and replay cameras switch in automatically during free throws and replays.
- **The net and rim are physically simulated, with simplifications.**
  - The ball's collisions use the rigid rim. The breakaway flex (up to about 7 cm on a dunk, a few millimetres on a rim hit) is visual and moves the net's top loops, but the ball does not bounce off the bent rim.
  - Knots collide with the ball, the glass and the plane of the ring, but not with each other, so a violently disturbed net can briefly fold through itself.
  - Instant replays re-run the net against the replayed ball, but the rim does not flex again in the replay.
  - The net's cost on the calculator is an estimate from instruction counts (see `PERFORMANCE.md`), not a measurement.
- **HIGH graphics differs from MED only for the follow and basket cameras:** HIGH adds spectators to the stands behind the broadcast camera, which the broadcast camera never shows.

## Platform

- **No sound.** The TI-Nspire CX II has no speaker.
- **Ndless needs to be reinstalled after a calculator reboot** unless the optional persistent install is used (see `INSTALL.md`). The game itself needs nothing besides Ndless.
- **Save files end in `.tns`** (`rh45cfg_a.tns`, `rh45cfg_b.tns`, `rh45fran_a.tns`, `rh45fran_b.tns`) so the OS document browser shows them and they can be backed up or copied to another calculator. They are data files, not programs: do not try to open them. Deleting them resets settings or the franchise.
- **TI-Nspire CX II Connect** (the Chromebook web app) has not been verified to accept every Ndless `.tns`. `INSTALL.md` gives alternatives (WebTILP, TiLP under Linux).

## Documentation

- The videos in `docs/video/` were rendered by the host tool (`rh45_host match` and `rh45_host netlab`) from the same game code at 640×480, 30 or 60 frames per second. They are not captures of a calculator.
- The screenshots in `docs/screenshots/` come from the host build running the same game code, scaled 2× to 640×480. They are not photos of a calculator screen.
- Screenshots 04–07, 21 and 22 were taken before the player rings and the soft-body net were added, so they show no ring and the older net. Screenshots 23 and 24 and both videos show the current game.
