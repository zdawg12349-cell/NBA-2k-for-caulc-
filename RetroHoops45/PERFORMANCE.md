# RETRO HOOPS 45 — Performance and memory

This report keeps **desktop (host) measurements** and **device (TI-Nspire CX II) figures** strictly separate.

## 1. Device (TI-Nspire CX II): **UNTESTED**

| Metric | Value |
|---|---|
| Frame rate on a real CX II | **UNTESTED** |
| Frame time on a real CX II | **UNTESTED** |
| Physics tick cost on a real CX II | **UNTESTED** |

No TI-Nspire CX II and no emulator with a usable OS image were available where this was built. The `.tns` was built with the Ndless SDK and has **never been executed on calculator hardware**. No device FPS figure is claimed.

**How to measure it on your calculator:**
- Release build: **Settings → FPS COUNTER: ON**. During a game, the top-left of the screen shows `NN FPS N.NMS`, the real frame rate and the average frame time, measured with the calculator's timer.
- Debug build (`make debug`): the same overlay is always on.
- Compare **Settings → GRAPHICS: LOW / MEDIUM / HIGH**. The difference is listed in §3.

### What the game does if the device is slow

The match runs a **fixed 60 Hz simulation**, with ball physics at 4 sub-steps (240 Hz).
- Each frame runs as many 60 Hz ticks as real time requires, **up to 4 per frame**.
- Below 15 FPS the game slows down instead of skipping physics. Collisions, the net and the rules never become frame-rate dependent.
- Button presses are buffered until a tick uses them, so no shot or pass input is lost at low FPS.

### Design budget (from the code)

These numbers come from the host benchmark but **do not depend on the CPU**: they are the work per frame.

| Quality | Triangles drawn per frame (avg / max) | Pixels filled per frame (avg) | Crowd sprites |
|---|---|---|---|
| LOW | 4,637 / 5,038 | ~97,350 | 1,336, half drawn per frame |
| MEDIUM | 6,996 / 7,713 | ~97,300 | 3,204 |
| HIGH | 6,996 / 7,713 (broadcast camera) | ~97,300 | 3,600 |

These include the player rings (two flat decals of 24 segments under the ball handler and the controlled player) and the flexing rims (each rim is now its own mesh so it can bend).

On the device, the rasterizer's inner loops are integer-only, because the ARM926EJ-S has no FPU. Gameplay, physics and transforms use `float`, which the compiler implements in software on this CPU (soft-float).

### Soft-body net cost: device figure is an **ESTIMATE, UNTESTED**

Each net has 84 knots and 156 cords. While a net is awake, each 60 Hz tick runs 4 sub-steps × 4 relaxation passes over every cord, which is 2,496 cord solves per tick.

The cord, integration and solid passes compile to integer-only ARM code with no library calls. This was checked in the disassembly of `net.o`: `satisfy`, `integrate` and `clampSolids` contain no `bl` instructions.

**How the estimate was made.** A taut cord takes about 96 ARM instructions in `satisfy` (about 126 when rope friction applies), including 8 multiplies. That is roughly 130 cycles on an ARM926EJ-S. 2,496 solves × ~130 cycles ≈ 325,000 cycles, plus integration and the ball tests.

**About 0.7–1.2 ms per awake net per tick at 396 MHz.** This is an estimate from instruction counts and has **not been measured on a calculator**.

When this cost applies:
- A net is awake only while it moves: about 2–3 s after the ball reaches it or the rim is hit.
- Normally only one net is awake at a time.
- A settled net with the ball more than 0.75 m away sleeps. A sleeping net costs one distance check per tick.

For scale: at 30 FPS (two ticks per frame), an awake net would take about 1.5–2.5 ms of a 33 ms frame.

## 2. Desktop / host: MEASURED

**Machine:** cloud container, Intel Xeon @ 2.30 GHz (4 vCPU), Linux x86-64, `g++ -O2`, hardware floating point.

**Command:**

```bash
make host
```

```bash
./build/host/rh45_host bench 60
```

The benchmark plays 60 s of game time (3,600 ticks) of an AI-vs-AI franchise-rules game for each quality setting. It renders every other tick, which models 30 FPS with 60 Hz physics. The renderer and HUD are the real game code, drawing into a 320×240 RGB565 buffer.

| Quality | Frame (3D + HUD) avg | Frame worst | Physics + AI tick | Host FPS equivalent |
|---|---|---|---|---|
| LOW | 0.527 ms | 0.957 ms | 0.011 ms | ~1,820 |
| MEDIUM | 0.859 ms | 4.334 ms | 0.013 ms | ~1,130 |
| HIGH | 0.898 ms | 2.298 ms | 0.015 ms | ~1,080 |

Raw output of that run:

```
RETRO HOOPS 45 host benchmark (60 s of game time per quality)
  LOW   ARENA + CROWD: meshes 25568 B + court textures 728280 B + crowd 29640 B = 783488 B (0.75 MB)
  LOW   mesh arena 438752 of 655360 B (arena + players + hoops), crowd 1336 spectators (29640 B), court textures 728280 B
  LOW   frame 0.527 ms (worst 0.957)  tick 0.011 ms  tris avg 4637 max 5038  pixels avg 97352  -> host 1818 FPS
  MED   ARENA + CROWD: meshes 30128 B + court textures 728280 B + crowd 29640 B = 788048 B (0.75 MB)
  MED   mesh arena 443312 of 655360 B (arena + players + hoops), crowd 3204 spectators (29640 B), court textures 728280 B
  MED   frame 0.859 ms (worst 4.334)  tick 0.013 ms  tris avg 6996 max 7713  pixels avg 97307  -> host 1129 FPS
  HIGH  ARENA + CROWD: meshes 30128 B + court textures 728280 B + crowd 29640 B = 788048 B (0.75 MB)
  HIGH  mesh arena 443312 of 655360 B (arena + players + hoops), crowd 3600 spectators (29640 B), court textures 728280 B
  HIGH  frame 0.898 ms (worst 2.298)  tick 0.015 ms  tris avg 6996 max 7713  pixels avg 97307  -> host 1079 FPS
sizes: MeshBuilder (build-time scratch) 43412 B, Match 64272 B, franchise::State 44460 B, league 19080 B, Settings 24 B, framebuffer 153600 B, depth 153600 B
```

**These host numbers say nothing reliable about calculator FPS.** The host CPU is a different architecture with hardware floating point, a large cache and a clock about 6× higher than the CX II's 396 MHz. They are useful for comparing quality levels and for catching performance regressions.

### Before/after the soft-body net and player rings (A/B, same machine, back to back)

This shared container's timings vary by ±20–40% from run to run. So the previous version (the commit before the soft-body net and rings) and this version were built side by side and benchmarked alternately with `bench 30`.

| Run | Version | LOW frame / tick | MEDIUM frame / tick | HIGH frame / tick |
|---|---|---|---|---|
| 1 | before | 0.656 / 0.013 ms | 1.008 / 0.015 ms | 1.043 / 0.015 ms |
| 1 | after | 0.512 / 0.009 ms | 0.737 / 0.010 ms | 0.729 / 0.010 ms |
| 2 | before | 0.530 / 0.010 ms | 0.894 / 0.013 ms | 0.741 / 0.010 ms |
| 2 | after | 0.508 / 0.009 ms | 0.821 / 0.011 ms | 0.777 / 0.010 ms |

The new version was not slower in either pair; the differences are within this machine's noise. It draws about 80 more triangles per frame on average (4,429 → 4,510 on LOW over 30 s).

**Net solver alone (host, measured).** A scratch micro-benchmark stepped one awake net for 20,000 ticks:
- ball away: 22–24 µs per tick;
- ball moving through the net: 26–30 µs per tick.

The device estimate is in §1.

Other host timings (same machine):
- Full test suite (`make test`): 59 tests, 6,140 checks, about 8–18 s in total depending on machine load. It includes 6 full Lebon games and a full simulated franchise season with playoffs.
- Simulating a franchise season, possession model for 45 teams × 88 games: about 25 ms.

## 3. Graphics quality presets

| Setting | LOW | MEDIUM (default) | HIGH |
|---|---|---|---|
| Lower-bowl seat tiers | 5 | 7 | 7 |
| Upper-bowl crowd | off | on | on |
| Near-side crowd (behind the broadcast camera; seen by the follow, basket and replay cameras) | off | off | on |
| Crowd sprites drawn | every 2nd | all | all |
| Cheering arm animation | off | on | on |
| Player and referee blob shadows | off | on | on |

In the default broadcast view HIGH draws the same triangles as MEDIUM. HIGH only adds crowd that the other cameras can see.

## 4. Memory report (device build)

From `arm-none-eabi-size`, `genzehn --info` and the benchmark's allocation accounting.

### Executable

| Item | Bytes |
|---|---|
| `dist/RetroHoops45.tns` on the calculator (compressed Zehn) | **231,005** |
| Zehn executable (inside the .tns) | 218,273 |
| Memory needed to load (genzehn: "bytes needed to load") | **1,089,444** |
| `.text` (code + read-only data) | 337,488 |
| `.data` | 35,432 |
| `.bss` (zero-initialised statics) | 707,088 |

Largest static buffers in `.bss`/`.data`:

| Buffer | Bytes | Purpose |
|---|---|---|
| `display::s_fb` | 153,600 | 320×240 RGB565 back buffer |
| `game::s_depth` | 153,600 | 16-bit depth buffer |
| `app::s_frozen` | 153,600 | Last match frame, shown behind the pause menu and other menus |
| `app::g_match` | 60,832 | The match state: up to 20 player slots, ball, both soft-body nets (fixed-point state plus a float mirror), referees |
| `game::s_replay` | 51,000 | Instant-replay ring buffer |
| `app::g_fr` | 44,460 | Franchise state (schedule, records, 360 player stat lines, playoffs) |
| `ui::s_cache` | 20,208 | Cached team emblems for menus |
| `app::g_league` | 19,080 | 360 generated players |
| `CLIP_KEYS` (.data) | 12,691 | Animation keyframes (65 clips, 259 keys) |

### Heap (allocated when a game starts)

| Allocation | Bytes |
|---|---|
| Renderer mesh arena: capacity, allocated once | 655,360 |
| ↳ used by a game: arena, player and referee meshes, hoops, rims, player rings, ball | 438,752 (LOW) / 443,312 (MED, HIGH) |
| Court texture with 3 mip levels | 728,280 |
| Crowd data, 3,600 spectators maximum | 29,640 |
| Player-model mesh builder (kept) | 43,412 |
| Arena/hoop mesh builders (temporary, freed after building) | 43,412 peak |
| **Heap total at peak** | **≈ 1.50 MB** |

**Estimated total RAM in a game: about 2.6 MB** (1.09 MB image + 1.50 MB heap). The CX II has 64 MB of SDRAM, shared with the OS.

### Arena + crowd budget (requirement: under 1 MB)

| Part | Bytes |
|---|---|
| Arena meshes (stands, furniture, LED boards) | 30,128 (MED/HIGH), 25,568 (LOW) |
| Court texture with mip levels | 728,280 |
| Crowd | 29,640 |
| **Total** | **788,048 B = 0.75 MB** (LOW: 783,488 B) |

### Save files

Each save is written to the slot that does not hold the newest valid copy, then read back and verified. A/B slots mean a power loss during a write cannot destroy the previous save.

| File | Bytes per slot | Slots |
|---|---|---|
| Settings (`rh45cfg_a/b.tns`) | 52 | 2 |
| Franchise (`rh45fran_a/b.tns`) | 44,488 | 2 |

Each file has a 28-byte header: magic `RH45`, kind, version, size, sequence, payload CRC-32 and header CRC-32.
