# RETRO HOOPS 45 — Design

## 1. Goals and constraints

**Target hardware:** TI-Nspire CX II.
- ARM926EJ-S at 396 MHz with **no FPU**.
- 64 MB SDRAM shared with the OS.
- 320×240 16-bit LCD.
- Keypad plus touchpad, no audio hardware.

**Platform:** native Ndless program, built with the official Ndless SDK. The only system interfaces used are:
- `libndls`: `lcd_init`, `lcd_blit`, `isKeyPressed`, `is_touchpad`, `touchpad_getinfo`, `touchpad_scan`, `msleep`;
- the SP804 timer 2 at `0x900D0020`, read directly. It is the same 32 kHz dual timer the SDK's own `msleep` uses, and its rate is checked against the RTC at `0x90090000`;
- standard C file I/O.

**Visual style:** late-90s low-poly real 3D. That means perspective-correct geometry, a depth buffer, flat shading with color ramps, and sprite crowds. The 3D is not faked with 2D.

**Everything gameplay-related is simulated:**
- The ball is a rigid sphere under real forces.
- Baskets are detected geometrically.
- The net is a soft-body cloth, and the rim flexes on its breakaway hinge.
- Fouls come from body contact.

**One engine for every mode.** Quick Play, Franchise games, sim-to-end and the attract demo all run the same `game::Match`.

## 2. Frame and tick structure (`src/main.cpp`, `src/interface/app.cpp`)

```
loop:
  input::poll()                       keys + touchpad -> edges / levels
  dt = timer delta
  app::frame(dt)
     menus: immediate-mode UI (ui.cpp)
     match: accumulate dt; run fixed 60 Hz game::tick() up to 4x;
            game::render() 3D scene; hud::draw() 2D overlay
  display::present()                  lcd_blit of the RGB565 back buffer
```

- Button presses are buffered in `s_pending` until a tick consumes them, so a tap shorter than a frame is never lost.
- If a frame needs more than 4 ticks, the game slows down instead of skipping simulation.

## 3. Rendering (`src/engine`)

**Math.**
- `math3d` holds float vectors and matrices for gameplay and camera work.
- It also has Q16 fixed-point matrices and a sine table for the per-vertex path.

**Mesh pipeline (`renderer.cpp`), per mesh:**
1. Bounding-sphere frustum cull.
2. model×view in float, converted once to a Q16 matrix.
3. Integer vertex transform (Q10 metres).
4. Projection with one integer division per vertex.
5. Outcode trivial accept/reject.
6. Screen-space back-face cull.
7. Flat shading from a precomputed 16-step color ramp per material.
8. Faces that touch the near plane or the guard band take a rare float clipping path.

**Rasterizer (`rasterizer.cpp`).**
- Integer only.
- Screen coordinates are 28.4 fixed point. The 16-bit depth buffer stores 1/z, cleared to 0, with larger values being closer.
- Modes:
  - solid;
  - test-only;
  - 50 % glass blend, used for the backboards;
  - darken, used for blob shadows;
  - lines and depth-tested sprite rectangles.

**Court floor.**
- A perspective-mapped, procedurally painted wood texture with team-colored paint, logos and lines.
- It has three mip levels (728 KB in total) and is drawn by a dedicated floor span routine.

**Characters (`entities/player_model.cpp`).**
- Low-poly articulated bodies, 15 bones, with rigid per-bone parts.
- Variation per player:
  - height scales the whole skeleton;
  - three builds: lean, normal, strong;
  - hair styles, skin tones, headbands and arm sleeves;
  - jersey and shorts in the team uniform, with the number painted on the jersey.
- Referees use the same model with striped shirts.

**Arena (`entities/stadium.cpp`).**
- Stand meshes split into sections for culling, courtside tables and benches, LED boards, and the walls.
- The crowd is up to 3,600 spectators drawn as depth-tested sprites. Their bobbing, cheering and standing animations are driven by game events.

**Hoops (`entities/hoop.cpp`).**
- Stanchion, arm, glass backboard with a target square, rim and hooks.
- Each rim and its bracket are a separate mesh, drawn rotated about the breakaway hinge at the board by that hoop's live flex angle.
- The net is drawn from the live simulation: 156 diamond cords plus the 12 rim loops. Cords on the far side of the net are shaded darker, so its shape reads in 3D. When the net is close to the camera (more than 64 px tall) the cords are 2 px wide.

**Player indicator (`entities/indicator.cpp`).**
- A ring on the floor around a player's feet, like the indicator in modern basketball games.
- Gold under whoever has the ball, cyan under the player you control when someone else has it, with a chevron pointing where the player faces.
- It pulses slightly (size and brightness). It is hidden during replays.
- It is a flat fixed-point mesh (a crisp emissive ring plus a 50% blended halo). It is drawn as a floor decal with a biased depth test (the same bias as the blob shadows), so it never flickers against the floor and players stand on top of it.
- The HUD arrow above the controlled player is kept.

**Cameras (`gameplay/scene.cpp`).**
- **Broadcast** (default): sideline, leads the play toward the attacked basket.
- **Follow**: behind the ball handler.
- **Basket**: baseline view of the attacked hoop.
- **Free throw**: automatic.
- **Replay**: automatic, orbits the player who made the play in slow motion.
- All cameras are critically damped springs.

## 4. Physics (`gameplay/physics.cpp`, `gameplay/net.cpp`)

**Integration.** 60 Hz tick with 4 sub-steps (240 Hz). Real-world SI units throughout.

**Forces.**
- Gravity: 9.81 m/s².
- Quadratic drag: k = 0.0206 m⁻¹, from Cd 0.47, a 0.0452 m² cross-section and a 0.62 kg ball.
- **Magnus lift**: ω × v, with k = 0.0045.

**Contacts.** Impulse-based, with restitution and Coulomb friction coupled to the ball's spin (hollow-sphere inertia).

| Surface | e (restitution) | μ (friction) |
|---|---|---|
| Floor | 0.79 | 0.55 |
| Rim | 0.58 | 0.30 |
| Backboard | 0.64 | 0.28 |

The rims are tori. Backboards, brackets, arms, stanchions and arena walls are boxes.

**Scoring (`ScoreTracker`).**
- A basket counts only when the ball's centre crosses the rim plane **downward, inside the ring**, and then keeps going down into the net.
- A ball that comes up through the ring from below is flagged and called as a violation.

**Net: a soft body (`gameplay/net.cpp`).**
- **Mesh.** 12 loops around the rim × 7 knot rings = 84 knots, tied in the diamond pattern of a real net: every knot hangs from the two nearest knots of the ring above, and the bottom loops are cinched by their own cords (156 cords).
- **Shape.** There is no stored animation and no spring pulling the net back to a pose. The cords are ropes (they pull when stretched and go slack when compressed). At start-up the knots fall under gravity until they settle, and that settled hang (0.45 m deep, tapering from the rim to a 25 cm bottom opening) becomes the rest shape.
- **Integration.** Position Verlet at 240 Hz (4 sub-steps per tick, the ball's own rate). Each sub-step relaxes the cords 4 times with an exact length projection.
- **Losses.** Light linear air drag plus quadratic drag (thin cords are light for their area). Rope friction applies only to cords yanked past 1% stretch: a cord snapping back after the ball squeezes through returns only part of that energy. A hanging net never reaches that strain, so its rest state is exact and it can sleep.
- **Ball contact.** The ball collides with every knot and with the middle of every cord, inside each relaxation pass. So a taut net holds the ball back, and the push it takes is the cords' tension. That momentum is taken off the ball (knot mass 0.4% of the ball, about 0.2 kg for the whole net). In measured swishes from 1.6–7 m, the ball's horizontal speed drops from 2.3–5.1 m/s to 0–1.5 m/s. The bottom of the net pops up 14–20 cm, and the net sways (more than 2 cm) for about 2 s before it sleeps.
- **Breakaway rim.** The rim is a damped spring (4.5 Hz, damping ratio 0.16) hinged at the board. A dunk dips its front about 7 cm. It snaps back and rings, and the top loops of the net ride on it, so the net whips. Hard rim hits make it ring by a few millimetres. The ball's collision uses the rigid rim; the flex only lasts while the ball is already through or away.
- **Rim jolt.** A rim hit kicks the knots up and out, fading toward the bottom loops.
- **Solids.** Knots stay below the ring and in front of the glass and its padding.
- **Fixed point.** The calculator's ARM9 has no FPU, so the solver works in 32-bit fixed point: Q20 metres relative to the rim centre, 64-bit products, and a table instead of a square root in the cord loop. The cord, integration and solid passes compile to integer-only ARM code with no soft-float calls. Float is used once per tick: the ball's position in, the momentum out, and a float mirror of the knots for rendering and tests. Being integer, the solver is bit-for-bit deterministic, and it behaves identically on the host and the device.
- **Sleeping.** A settled net with the ball away sleeps and costs nothing. The ball coming within 0.7 m, a rim hit or a dunk wakes it. Replays step the live net with the replayed ball.

**Shot trajectories.**
1. The make/miss outcome is drawn from the make probability. A green release or a LEBON shot is always a make.
2. A solver searches for a release velocity, arc and spin that **physically produces** that outcome under the full ball/rim/board/net simulation.
3. The ball is then flown by the physics: it touches what it touches, and a make drops through the net.

There are no canned miss animations. A miss is a real flight that the rim and board send wherever physics sends it. Tests check that solved makes always score with live nets and that solved misses never do.

## 5. Players and animation (`gameplay/players.cpp`, `animation/`)

**Skeleton:** 15 bones. Pelvis, chest, head, 3 per arm, 3 per leg.

**Clips.**
- 65 keyframed clips with 259 keys, written by hand in `assets/animations/clips.txt`.
- Keys are interpolated with Catmull-Rom.
- Clips carry events, such as the ball release, contact and foot plant.

**Animator.**
- Cross-fades, an upper-body layer (shoot or pass while running) and mirroring for left-hand variants.
- Locomotion blends walk, run and sprint, with stride-matched playback rate scaled by body height.

**Personality.** Each player gets a small deterministic lean, arm swing, head tilt and reaction delay from his jersey number and name, plus a personal shot arc.

**Player state machine:** free, hold, dribble move, shoot, drive finish (layup or dunk), pass, steal, block, rebound, stumble, fall, get-up, react, foul grab, free throw, jump ball, bench, alley-oop.

**Attributes.** There are 15, each 25–99:

| Attribute | Abbreviation |
|---|---|
| Speed | SPD |
| Acceleration | ACC |
| Ball handling | HND |
| Three-point | 3PT |
| Mid-range | MID |
| Layup | LAY |
| Dunk | DNK |
| Passing | PAS |
| Steal | STL |
| Block | BLK |
| Rebound | REB |
| Defense | DEF |
| Stamina | STA |
| Jumping | JMP |
| Strength | STR |

Every one feeds a gameplay formula: movement, dribble-move outcomes, shot skill per type, pass speed and accuracy, steal reach and chance, block reach, rebound positioning and jump, contests, energy drain, jump height, and contact mass in collisions.

**Energy.**
- Sprinting and playing drain it; the bench and breaks restore it.
- Tired players move slower, shoot worse and have smaller green windows.

## 6. Shooting (`gameplay/shooting.cpp`)

**Shot type** comes from distance, movement, traffic and ratings: layup, dunk, floater, close shot, jumper, fadeaway, three, set shot, free throw, alley-oop.

**Human shots.**
- Holding SHOOT fills a meter tied to the jump animation.
- The **green window** is centred on the ideal release. Its width depends on:
  - shot skill;
  - contest (nearest defender and whether he is jumping);
  - energy;
  - shot type;
  - distance (it shrinks quickly beyond 8 m);
  - difficulty: EASY 1.4×, NORMAL 1.0×, HARD 0.72×.
- A green release is **always** on target.

**Outside green, the make probability is:**
- shot skill, scaled by distance and type;
- × contest;
- × energy;
- × timing factor (0.52 + 0.48 × quality of release);
- × movement penalty;
- × difficulty factor.

**CPU shots** draw a timing error from a normal distribution whose width depends on shot skill and difficulty, then follow the same model.

**Blocks** are physical: the defender's hand must reach the ball. A block before the ball's peak is legal; touching it on the way down above the rim is goaltending. **LEBON's shots are unblockable** (a block attempt always misses him), and he never takes a miss path.

## 7. AI (`gameplay/ai.cpp`)

**Offense.**
- 5-out spacing whose formation spots depend on team style (THREE, POWER, PACE, DEFENSE, BALANCED, SLASH).
- Cuts, ball screens, pick-and-roll, crashing the glass and getting back in transition.

**Ball handler.**
- Compares the **expected value** of shooting (make chance × points × openness), driving (finishing ratings, lane, handle edge against the defender, rim protection) and the best pass (receiver's shot value × openness − lane risk).
- Corrections on top of that:
  - Urgency rises as the shot clock drops below 11 s.
  - A stagnant dribble swings the ball.
  - A set defender in the lane makes the handler gather instead of charging.
  - Dribble moves target the defender's shoulder.
- Late-game clock management: the leading team milks the clock, and a trailing team launches.

**Defense.**
- Man-to-man assignments with help and switching.
- Contests timed to the release, block attempts at the release point, steal gambles weighted by STL and difficulty, box-outs and rebound jumps.
- Box-outs: when a shot goes up, a defender whose man is near the rim steps between them and seals him. While sealed (and for about 0.7 s after), the defender's contact mass rises with rebounding and strength, so a crashing player cannot simply push through. A human defender gets the same seal by standing still in that spot.
- Late-game intentional fouls when trailing.

**Difficulty changes:**
- CPU reaction time: 0.55 / 0.35 / 0.20 s;
- shot selection quality;
- timing error;
- steal aggression;
- CPU movement speed: 0.93 / 1.0 / 1.03;
- make probability: CPU 0.88 / 1.0 / 1.08, human 1.08 / 1.0 / 0.94;
- the human's green window.

## 8. Rules and referees (`gameplay/rules.cpp`)

**Match phases:** intro, jump ball, live, whistle, inbound, free throws, timeout, quarter end, halftime, game over.

**Clocks.**
- The game clock stops on whistles, out of bounds, made baskets in the last 2 minutes of the 4th quarter and overtime, timeouts and free throws.
- It restarts on a touch after an inbound.
- Shot clock: 24 s, reset to 14 s after an offensive rebound.
- If the shot clock expires while a shot is in the air, play goes on. A make counts; if the ball misses the rim, the violation is called.

**Fouls come only from contact** (see `checkContacts`).
- Every body collision has a closing speed, a hitter and a victim, decided by relative velocity along the contact normal and by mass (strength and height).
- **Charge:** the ball handler runs over a set defender who is outside the restricted area and has not been beaten.
- **Blocking:** the defender moves into the handler.
- **Shooting foul:** contact on a shooter. A takeoff charge needs a set defender.
- **Reach-in:** a steal attempt that hits the body instead of the ball.
- **Push:** an airborne or boxing-out player is hit from behind.
- Light contact is incidental and play continues, though players may still stumble or fall.
- The chance that a contact is called rises with its severity, so the referees never call a foul without contact.

**Bookkeeping.**
- Personal fouls: 6 and the player fouls out.
- Team fouls per quarter: 5 and the bonus starts.
- And-ones; free throws use the same shot meter.

**Violations:** travel (steps after picking up the dribble), double dribble, backcourt, 3 seconds in the lane, goaltending and basket interference, 5-second inbound, free-throw lane violations, out of bounds and the shot clock.

**Referees.** Three 3D referees position themselves around the play and perform the matching signal (foul, charge, blocking, travel, three-point attempt and others) on every whistle.

**Substitutions.**
- Queued subs happen at the next dead ball.
- Automatic subs use energy, fouls and the game situation.
- Fouled-out players are always replaced.

## 9. Teams and rosters (`src/teams`)

**45 original teams.** Each has a city, nickname, abbreviation, three colors, home and away uniforms, a procedural emblem (19 shapes), a play style and offense/defense tendencies.

**Rosters.**
- 8 players per team: PG, SG, SF, PF, C plus 3 bench players.
- Generated deterministically from a seed using position templates, team rating, play style and name pools. There are no duplicate full names in the league.

**LEBON** is a single constant `Player`, not part of the league array.
- He is added only by `buildRoster` when `allowLebon && mode == MODE_QUICK && team == CAKERS`.
- Quick Play is the only screen that sets `allowLebon`.
- Franchise copies the league array, which cannot contain him.
- `loadState` rejects any save whose players carry the LEBON flag.
- Tests check all of the above.

## 10. Franchise (`system/franchise.cpp`)

**Schedule.**
- Circle method on 46 slots (45 teams plus a bye), giving 45 single round-robin rounds plus 45 mirrored return rounds: 90 rounds and 88 games per team.
- Home and away alternate Berger-style, so no team plays more than 3 home or 3 road games in a row (tested).
- The schedule is deterministic from the season seed.

**Game days.**
- The user's game runs on the full match engine with 4-minute quarters and a 45 s halftime.
- Every other game uses a **possession-level simulation** driven by the same 15 attributes, play style, lineup and fatigue. It is tuned so league scoring matches the engine: about 38 points per team per 16-minute game.

**Between games.**
- Fatigue carries over: energy recovers 22 per day.
- Progression runs every 15 rounds and again in the off-season, where everyone ages a year. Young players grow toward their potential and players over 30 decline.

**Playoffs.**
- The top 16 by win %, then point differential, then wins.
- Best-of-3 series, with the higher seed at home in games 1 and 3, on a fixed bracket (1–16, 8–9, 5–12, …).
- Then a champion and the next season.

## 11. Save files (`system/save.cpp`)

**Layout:** a 28-byte header followed by the payload.

| Header field | Notes |
|---|---|
| magic | `RH45` |
| kind | `CNFG` or `FRAN` |
| version | |
| size | payload size |
| sequence | increases with every save |
| payload CRC-32 | |
| header CRC-32 | |

**Writing.** Each save goes to `<name>_a.tns` and `<name>_b.tns` alternately. A write always goes to the slot that does **not** hold the newest valid copy, and it is read back and verified.

**Reading.** The loader picks the valid slot with the highest sequence number. A corrupt, truncated, wrong-version or impossible file (bad team indices, out-of-range records, a LEBON flag) is rejected, and the other slot is used.

## 12. Testing (`tests/`)

The host test suite builds the same core sources with `-DRH_HOST` and drives the real engine. Run it with `make test`. It has 59 tests in 12 suites.

| Suite | Tests | What it checks |
|---|---|---|
| rules | 11 | 3 seconds (only in the lane, the count resets when you step out); travel after picking up the dribble (pivoting and a live dribble are legal); double dribble; backcourt; shot-clock violation, clock stopping and the 24 s reset; dribbling out of bounds; team fouls, bonus (one foul earlier in overtime) and foul-out with no return; 2 or 3 free throws on shooting fouls, offensive-foul turnovers; intentional fouls called about 93% of the time on contact and never on a grab that misses; goaltending counts the basket; free throws use the meter and the clock stays stopped |
| shooting | 6 | the green window grows with skill and shrinks with contest, distance past 8 m, difficulty (human only), fatigue and shot type; make chance falls with poor timing, distance, fatigue, contest and movement; 16 timed human releases from 8 spots are all green and all score (including one where the shot clock expires in flight); mistimed releases are never green; LEBON is green on wild releases, cannot be blocked and scores every time; regular shots can be blocked on the way up |
| rebound | 3 | a sealed box-out holds its spot against a crashing player; AI defenders box out in real games; a human standing still between his man and the rim seals him, a moving one does not |
| physics | 6 | bounce height, coming to rest, a solid rim, the backboard, centre drops score and outside drops do not, the ball going up through the ring is flagged |
| solver | 4 | planned makes always score with live nets, planned misses never do, bank shots use the glass, determinism |
| net | 9 | the net hangs under gravity in a taper with a rest state that does not drift, settles and sleeps; a swish deforms it and slows the ball; four real jumpers each lose most of their horizontal speed, pop the bottom 6–35 cm without flipping it to the rim, sway for over 0.8 s and sleep; the ball never sticks; a dunk bends the rim, which rings back and settles exactly; knots never enter the glass or rise above the ring; the fixed-point solver is bit-for-bit deterministic; dunk and rim reactions differ |
| animation | 5 | every clip has a valid duration, events in range and finite poses, moves over its length and loops seamlessly; release, contact and bounce events where actions need them, ordered before landing; event firing, playback rate, cross-fade and per-frame continuity; mirroring symmetry; per-player movement variation |
| memory | 3 | arena + crowd under 1 MB at every quality; match meshes fit the mesh arena and repeated games do not grow it; static structures and the total stay within budget |
| match | 5 | full AI games complete without stalls and the points add up; idle-human games never get stuck; **6 full Lebon games with every field goal and free throw made**; Lebon is absent from the league and Franchise |
| save / settings | 3 | A/B slot round trips, corruption falls back to the previous copy, settings sanitizing |
| franchise | 4 | double round-robin schedule, simulated box scores add up, a full season with playoffs and save/load, a franchise game played on the engine and recorded |

Rules tests park the players who are not under test away from the play each tick, so each check isolates one rule instead of depending on what the AI does.

`tests/host_runner.cpp` provides the benchmark and drives the real app with key scripts to produce the screenshots in `docs/screenshots`.
