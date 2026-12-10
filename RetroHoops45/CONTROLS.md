# RETRO HOOPS 45 — Controls

All controls use real TI-Nspire CX II keys. The defaults keep your left hand on the `ctrl / shift / tab / var / del` cluster and your right hand on the touchpad or the number pad.

## Default keys

| Key | Offense (you have the ball) | Defense | Elsewhere |
|---|---|---|---|
| **Touchpad** or **8 4 6 2** (+ **7 9 1 3** diagonals) | Move / aim passes | Move. **Box-out:** when a shot goes up, let go of the stick between your man and the rim (within about 1.3 m of him) and you seal him off automatically | Menus: up/down/left/right |
| **ctrl** — SHOOT | **Hold** to rise, **release** at the top (shot meter). **Tap** = pump fake | Jump to **block** / contest | Loose ball nearby: jump for the **rebound**. Free throw: hold and release with the meter. Jump ball: press to **jump** |
| **shift** — PASS | Pass to the teammate in the direction you push. Pass type is automatic: chest, bounce (crowded lane), overhead (long), quick (with sprint) | **Steal** attempt (reach from the side, not through the body) | No ball: call for the ball. Inbounding: pass in |
| **tab** — SPRINT | Hold for turbo (drains energy) | Hold for turbo | |
| **var** — MOVE / SWITCH | **Dribble move**, chosen by the direction you push (table below). Holding a picked-up ball: start dribbling again, but only if you have not dribbled yet, otherwise it is a double dribble | **Switch** to the defender nearest the ball | |
| **del** — LOB | Lob pass; to a cutter it becomes an **alley-oop** | | |
| **=** — FOUL | | **Intentional foul** (grab). The referee calls it 93% of the time | |
| **doc** — CAMERA | Cycle cameras: broadcast → follow → basket | same | |
| **esc** — PAUSE | Pause menu. `esc` always pauses; remapping PAUSE adds a second pause key | same | Menus: back |
| **enter** or **touchpad click** | | | Menus: select / confirm |

**Who is who on the court.** A glowing **gold ring** on the floor marks whoever has the ball, with a chevron pointing where that player faces. When someone else has the ball, a **cyan ring** marks the player you control (the arrow above that player's head also stays). After **var** — SWITCH, the cyan ring jumps to your new defender.

## Dribble moves (`var` + direction)

| Direction you push | Move |
|---|---|
| Nothing (stick centred) | Hesitation (stop, then explode forward) |
| Toward the hand without the ball | Crossover (+ `tab` held: behind the back) |
| Forward | Between the legs (+ `tab` held: spin) |
| Backward | Step-back |
| Any other direction | Between the legs |

How a move turns out depends on ball handling, speed and acceleration against the defender's defense, speed and acceleration:
- A big edge leaves the defender beaten for a moment; the best moves can drop him to the floor (ankle breaker).
- A bad edge lets him poke the ball loose.

## Shooting

- **Hold `ctrl`.** The player gathers and rises, and the meter beside him fills.
- **Release in the GREEN window** for a guaranteed make, unless the shot is legally blocked.
- **Green window size** depends on:
  - the shot skill for that shot type;
  - how closely you are guarded;
  - energy;
  - distance (it shrinks quickly beyond 8 m);
  - difficulty: EASY 1.4×, NORMAL 1.0×, HARD 0.72×.
- **Outside green**, the make chance comes from shot skill, distance, shot type, how close you were to the ideal release, the contest, stamina and whether you were moving.
- **Near the rim while driving**, `ctrl` gives a layup or a dunk; the shot type is chosen from your position, traffic and dunk rating.
- **Free throws** use the same meter. If you wait 10 seconds the shot goes automatically.
- You can turn the meter off in Settings. The timing still counts; the meter simply stops being drawn.

## Pause menu (`esc`)

| Item | What it does |
|---|---|
| RESUME | Back to the game |
| SUBSTITUTIONS | Pick a player on the floor, then one from the bench. The sub happens right away if the ball is dead, otherwise at the next dead ball |
| CALL TIMEOUT | Uses one of your 7 timeouts. Allowed when your team has the ball or the ball is dead |
| CAMERA | Broadcast / follow / basket |
| BOX SCORE | Live box score (3 pages, ← →) |
| CONTROLS | Control reference |
| SIM TO END | The CPU plays the rest of the game for both teams with the same match engine. In Franchise the result counts |
| QUIT GAME | Leave the game. Quick Play: the result is lost. Franchise: the game stays unplayed |

Other in-game keys:
- Any key skips an instant replay.
- In Quick Play, `enter` also skips the halftime break. Franchise halftime always lasts exactly 45 seconds.

## Remapping

**Main menu → CONTROLS** (or **Settings → CONTROLS / REMAP**):

1. Select an action, press `enter`, then press the new key.
2. If another action already uses that key, the two actions swap keys, so no key is ever bound twice.
3. **RESET TO DEFAULTS** restores the table above.

Some keys cannot be assigned:
- The movement keys (touchpad arrows and `1 2 3 4 6 7 8 9`).
- `enter` and touchpad click (menu keys).
- `esc` can only go on PAUSE: it always pauses. Pressing `esc` while waiting for a key cancels the remap.

Key bindings are saved with the other settings in `rh45cfg_a.tns` / `rh45cfg_b.tns`.

## Menus

| Key | Action |
|---|---|
| Touchpad or `8` / `2` | Move the cursor |
| `4` / `6` (or touchpad left/right) | Change a value or page |
| `enter` or touchpad click | Select |
| `esc` | Back. From the franchise hub: save and exit |

Holding a direction repeats it after 0.35 s.
