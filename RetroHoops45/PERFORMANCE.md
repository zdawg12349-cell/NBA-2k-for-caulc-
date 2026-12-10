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
| LOW | 4,543 / 4,897 | ~97,100 | 1,336, half drawn per frame |
| MEDIUM | 6,901 / 7,568 | ~97,100 | 3,204 |
| HIGH | 6,901 / 7,568 (broadcast camera) | ~97,100 | 3,600 |

On the device, the rasterizer's inner loops are integer-only, because the ARM926EJ-S has no FPU. Gameplay, physics and transforms use `float`, which the compiler implements in software on this CPU (soft-float).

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
| LOW | 0.544 ms | 3.708 ms | 0.011 ms | ~1,770 |
| MEDIUM | 0.805 ms | 3.572 ms | 0.011 ms | ~1,210 |
| HIGH | 0.817 ms | 4.111 ms | 0.011 ms | ~1,190 |

Raw output of that run:

```
RETRO HOOPS 45 host benchmark (60 s of game time per quality)
  LOW   ARENA + CROWD: meshes 25568 B + court textures 728280 B + crowd 29640 B = 783488 B (0.75 MB)
  LOW   mesh arena 433224 of 655360 B (arena + players + hoops), crowd 1336 spectators (29640 B), court textures 728280 B
  LOW   frame 0.544 ms (worst 3.708)  tick 0.011 ms  tris avg 4543 max 4897  pixels avg 97140  -> host 1769 FPS
  MED   ARENA + CROWD: meshes 30128 B + court textures 728280 B + crowd 29640 B = 788048 B (0.75 MB)
  MED   mesh arena 437784 of 655360 B (arena + players + hoops), crowd 3204 spectators (29640 B), court textures 728280 B
  MED   frame 0.805 ms (worst 3.572)  tick 0.011 ms  tris avg 6901 max 7568  pixels avg 97095  -> host 1208 FPS
  HIGH  ARENA + CROWD: meshes 30128 B + court textures 728280 B + crowd 29640 B = 788048 B (0.75 MB)
  HIGH  mesh arena 437784 of 655360 B (arena + players + hoops), crowd 3600 spectators (29640 B), court textures 728280 B
  HIGH  frame 0.817 ms (worst 4.111)  tick 0.011 ms  tris avg 6901 max 7568  pixels avg 97095  -> host 1191 FPS
sizes: MeshBuilder (build-time scratch) 43412 B, Match 58272 B, franchise::State 44460 B, league 19080 B, Settings 24 B, framebuffer 153600 B, depth 153600 B
```

**These host numbers say nothing reliable about calculator FPS.** The host CPU is a different architecture with hardware floating point, a large cache and a clock about 6× higher than the CX II's 396 MHz. They are useful for comparing quality levels and for catching performance regressions.

Other host timings (same machine):
- Full test suite (`make test`): 54 tests, about 8 s in total. It includes 6 full Lebon games and a full simulated franchise season with playoffs.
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
| `dist/RetroHoops45.tns` on the calculator (compressed Zehn) | **226,614** |
| Zehn executable (inside the .tns) | 213,882 |
| Memory needed to load (genzehn: "bytes needed to load") | **1,074,360** |
| `.text` (code + read-only data) | 331,748 |
| `.data` | 35,416 |
| `.bss` (zero-initialised statics) | 697,896 |

Largest static buffers in `.bss`/`.data`:

| Buffer | Bytes | Purpose |
|---|---|---|
| `display::s_fb` | 153,600 | 320×240 RGB565 back buffer |
| `game::s_depth` | 153,600 | 16-bit depth buffer |
| `app::s_frozen` | 153,600 | Last match frame, shown behind the pause menu and other menus |
| `app::g_match` | 54,828 | The match state: up to 20 player slots, ball, nets, referees |
| `game::s_replay` | 51,000 | Instant-replay ring buffer |
| `app::g_fr` | 44,460 | Franchise state (schedule, records, 360 player stat lines, playoffs) |
| `ui::s_cache` | 20,208 | Cached team emblems for menus |
| `app::g_league` | 19,080 | 360 generated players |
| `CLIP_KEYS` (.data) | 12,691 | Animation keyframes (65 clips, 259 keys) |

### Heap (allocated when a game starts)

| Allocation | Bytes |
|---|---|
| Renderer mesh arena: capacity, allocated once | 655,360 |
| ↳ used by a game: arena, player and referee meshes, hoops, ball | 433,224 (LOW) / 437,784 (MED, HIGH) |
| Court texture with 3 mip levels | 728,280 |
| Crowd data, 3,600 spectators maximum | 29,640 |
| Player-model mesh builder (kept) | 43,412 |
| Arena/hoop mesh builders (temporary, freed after building) | 43,412 peak |
| **Heap total at peak** | **≈ 1.50 MB** |

**Estimated total RAM in a game: about 2.6 MB** (1.07 MB image + 1.50 MB heap). The CX II has 64 MB of SDRAM, shared with the OS.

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
