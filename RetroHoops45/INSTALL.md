# Installing RETRO HOOPS 45

You need:
- A **TI-Nspire CX II** (non-CAS). The program was written for this model.
- **Ndless** installed on it. Ndless lets the calculator run native programs; RETRO HOOPS 45 is one.
- The file **`dist/RetroHoops45.tns`** from this repository (226,614 bytes).

> The game has been built but **not yet run on a real calculator**. See [KNOWN_LIMITATIONS.md](KNOWN_LIMITATIONS.md).
> If something goes wrong on hardware, the in-game FPS counter (Settings) and the debug build (`make debug`) are there to help.

---

## 1. Check your calculator's OS version

On the calculator, press `home` → **Settings** → **Status** (on some OS versions: **About**). Note the OS version.

The latest official Ndless release at the time of writing is **r2023** ("Ndless r2023 for TI-Nspire OS <= v6.4.0.74"). It lists these CX II / CX II-T OS versions as supported:

| CX II OS | Ndless installer file |
|---|---|
| 5.2.0.771, 5.3.0.564 | `ndless_installer_5.2.0-5.3.0.tns` |
| 6.2.0.333, 6.4.0.74 | `ndless_installer_4.5.5-6.2.0-6.4.0.tns` |

The Ndless release notes add: *"If your CX II is running OS 6.3, Ndless cannot be installed directly. Instead, you can upgrade to 6.4.0.74 to use Ndless."*

Ndless support changes over time. **Always check the official README first:** <https://github.com/ndless-nspire/Ndless>.

Two warnings:
- Do not update to an OS version Ndless does not list yet.
- Ndless is unofficial software. Its README warns that the Ndless team is not responsible for data loss. Back up your documents first.

## 2. Install Ndless

These steps follow the official Ndless README:

1. Download the latest release from <https://github.com/ndless-nspire/Ndless/releases>.
2. On the calculator, create a top-level folder named **`ndless`**.
3. Transfer **the installer that matches your OS** (table above) and **`ndless_resources.tns`** into that folder. Transfer methods are in step 3 below.
4. On the calculator, open the installer from the document browser and wait.
   - On 6.2.0.333 / 6.4.0.74, press an alphanumeric key when asked.
   - If it fails or reboots, try again until it works.

**After a reboot:** a standard Ndless install does not survive a calculator reboot. If the game stops opening, run the installer again. On OS 6.2/6.4, the Ndless README also describes an optional **persistent** install (`persistent_6.2.0-6.4.0.tns`, renamed to `persistent.tns`). Read its warnings before using it.

## 3. Transfer the game

Copy `RetroHoops45.tns` into **any** folder on the calculator, for example a folder named `games`. To start the game, open it from the document browser (`home` → **My Documents**).

### From a Chromebook

ChromeOS cannot run the Windows/macOS *TI-Nspire CX Student Software*. You have two browser-based options and one Linux option.

#### Option A: TI-Nspire CX II Connect (Texas Instruments' web app)

1. Use Google Chrome (TI lists Chrome 90 or later). Your browser needs WebUSB, which Chrome has.
2. Go to **<https://nspireconnect.ti.com>**.
3. Connect the calculator to the Chromebook with its USB cable. A USB-C-only Chromebook needs a USB-A-to-USB-C adapter.
4. Choose **File Transfer** → **TO CALCULATOR**.
5. Pick `RetroHoops45.tns` (and, when installing Ndless, the installer and `ndless_resources.tns`) and the target folder.

TI's guide is at <https://education.ti.com/en/products/computer-software/ti-nspire-cx-ii-connect>.

> We have not verified that Connect accepts every Ndless `.tns` file.
> If it refuses a file, use option B or C.

#### Option B: WebTILP (community web transfer tool)

The Ndless release notes name **N-Link, WebTILP and the TI-Nspire Computer Software** as transfer tools. WebTILP runs in Chrome over WebUSB, which makes it the community option for ChromeOS. Steps:

1. Open WebTILP in Chrome. It is published by the TI-Planet community (<https://tiplanet.org>); search for "WebTILP".
2. Connect the calculator and allow the USB permission prompt.
3. Upload the `.tns` files into the target folder.

#### Option C: Linux on ChromeOS (Crostini) + TiLP

CX II support depends on the TiLP/libticalcs version your distribution ships. If it does not detect the calculator, use option A or B.

1. Turn on **Settings → Advanced → Developers → Linux development environment**.
2. Open the Terminal and run:

   ```bash
   sudo apt-get update
   ```

   ```bash
   sudo apt-get install tilp2
   ```

3. Plug in the calculator.
4. In **Settings → Advanced → Developers → Linux → Manage USB devices**, give Linux access to the TI-Nspire.
5. Start `tilp` and send the files.

### From Windows or macOS

Use the **TI-Nspire CX Student Software** (or *Teacher Software*), or TI-Nspire CX II Connect. Drag the `.tns` files into the calculator's folders.

### From Linux

Use TiLP (`tilp2` package), N-Link, or TI-Nspire CX II Connect in Chrome or Chromium.

## 4. First launch

1. Open `RetroHoops45.tns`. The title screen shows a CPU-vs-CPU attract game. Press `enter`.
2. **Quick Play** starts a single game. **Franchise** starts a season.
3. Settings and franchise saves are written **next to the game file**:

   | File | Contents |
   |---|---|
   | `rh45cfg_a.tns`, `rh45cfg_b.tns` | Settings |
   | `rh45fran_a.tns`, `rh45fran_b.tns` | Franchise save |

   - Keep these files in the same folder as the game.
   - These save files are not documents: don't open them from the document browser.
   - Deleting them resets settings or the franchise.

If the calculator is low on space, saving fails and the game shows "SAVE FAILED - CHECK FREE SPACE". A franchise save needs about 44.5 KB per slot, about 89 KB in total.

---

## Building from source

The repository already contains a built `dist/RetroHoops45.tns`. To rebuild it, use Linux. A Chromebook's Linux container works.

### 1. Install the Ndless SDK

```bash
sudo apt-get install git build-essential php-cli libboost-program-options-dev zlib1g-dev libgmp-dev libmpfr-dev libmpc-dev texinfo gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib python3 zip
```

```bash
sudo NDLESS_SDK=/opt/ndless-sdk ./tools/setup_ndless_sdk.sh
```

`tools/setup_ndless_sdk.sh` clones the **official** Ndless repository and builds the SDK at `/opt/ndless-sdk`. That covers crt0, libndls, libsyscalls, nspire-io, zlib, genzehn and the Zehn loader. It has two modes:

- **`ubuntu` (default):**
  - Uses the distribution's Arm GNU toolchain (`arm-none-eabi-gcc`).
  - Applies two small compatibility steps, both explained at the top of the script: `PATH_MAX` for libsyscalls, and a newlib `libc.a` copy without newlib's own malloc and abort, matching the official `-DMALLOC_PROVIDED -DABORT_PROVIDED` configuration.
  - **The shipped `.tns` was built this way, with arm-none-eabi-gcc 13.2.1.**
- **`official`:**
  - Runs Ndless' own `toolchain/build_toolchain.sh` (binutils 2.44, GCC 14.2, newlib 4.5).
  - Takes about an hour and needs access to the GNU mirrors.

### 2. Build

```bash
make release
```

This produces `dist/RetroHoops45.tns`. Other targets:

```bash
make debug
```

```bash
make test
```

```bash
make desktop
```

`make debug` builds with the FPS overlay always on. `make test` runs the host test suite. `make desktop` builds a playable SDL2 version for Linux; it needs `libsdl2-dev`.

Set `NDLESS_SDK` if the SDK is not in `/opt/ndless-sdk`.
