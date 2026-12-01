# ReLink-LinuxMac

**Zelda OOT Remake Recomp, on Linux and macOS.** An unofficial static recompilation of *The Legend of Zelda: Ocarina of
Time* (the Switch 2 remake) into a native Linux (and soon macOS) game: the game's code is translated to PC code and
compiled on your machine, with no emulator.

ReLink-LinuxMac is a fork of [Project ReLink](https://github.com/pixl27/ProjectReLink) by pixl27 that builds and plays it
on Linux: Ubuntu and Debian, Fedora and Nobara, Arch and their relatives, with one script. macOS is
[in progress](#macos).

**No game files are in this repository.** ReLink builds the game on your PC from your own copy.

**Help:** report problems on [this fork's issues](https://github.com/L0G1S/ReLink-LinuxMac/issues) with your logs
([Reporting a result](#reporting-a-result) says which). The [Project ReLink Discord](https://discord.gg/RFNUtCQk8j) is
upstream's community, for questions about the game itself.

## The game version you need

ReLink works with **one version of the game**: the Switch 2 remake with its update installed.

| | |
|---|---|
| Program | `0400486024DEC000` |
| Update | v131072 |
| Build | `e0f3ccfa` |

Other versions do not work: `setup.sh` checks your copy and says so before it builds anything. Your copy is either a
`.nup` file, or the game's `romfs` and `exefs` folders.

## Install and play

```bash
git clone https://github.com/L0G1S/ReLink-LinuxMac.git
cd ReLink-LinuxMac
./setup.sh
```

Run it as your own user: it asks for `sudo` only to install packages, and only for the ones that are missing. It:

1. installs the build's packages with your distribution's package manager (`./setup.sh --print-deps` lists them):
   clang and lld, the C++ library's static archive, Python with venv, FFmpeg's development files, SDL 2, the Vulkan
   loader and `vulkaninfo`. Your GPU's own Vulkan driver (Mesa, or NVIDIA's) is yours to have;
2. makes a Python environment in `.relink/venv` with the build's modules (`scripts/linux/requirements.txt`);
3. downloads two files of the upstream release that matches this checkout (about 25 MB, checked by size and SHA-256): the
   play profile into `work/`, and the pinned Vulkan, SPIR-V and VulkanMemoryAllocator headers into `.relink/cpm`. They
   hold no game data;
4. checks the PC: CPU, memory, compiler, FFmpeg, SDL, the Vulkan loader and your GPU;
5. asks for your copy of the game: a `.nup` (it lists the ones in Downloads, Desktop and Documents; you can also type a
   path or drop the file on the terminal) or a folder holding `exefs` and `romfs`. It checks the version, asks where the
   game goes (`~/Games/ReLink`) and in which language, then builds it. That takes 10 to 45 minutes and about 60 GB free;
6. offers a **Project ReLink** entry in your applications menu.

Then play with `~/Games/ReLink/relink` or the menu entry.

| Option | What it does |
|---|---|
| `--nup <path>`, `--out <folder>`, `--language <code>` | answer the questions ahead of time |
| `-y`, `--yes` | ask nothing: packages installed and defaults taken without a question |
| `--jobs <n>` | compilers at once (fewer on a PC short of memory) |
| `--skip-deps` | install no packages (they are still checked) |
| `--no-build` | stop once everything is installed and checked (testing phase 0) |
| `--selftest` | build and check what can be built without the game (testing phase 1) |
| `--update` | build the folder of the last build again, with this checkout |
| `--print-deps` | print this distribution's package list |

The first start is long, once: the game prepares its shaders, builds its graphics pipelines for your driver's cache and
makes the compute pipelines play is known to use, with a progress screen. It does that part again after a graphics driver
update, so that the first visit of a place does not stutter while the driver compiles, and after an update of ReLink that
changes the renderer's shader code or state. Let it finish: after a start
closed during the preparation, the next one leaves out the driver's part, which is then built as you play.

![The first start: the night ends as the game gets ready](docs/loading.png)

### What you need

- **Linux:** a distribution of the Debian/Ubuntu, Fedora or Arch family. `setup.sh` tells them apart by
  `/etc/os-release`, so Nobara, Mint, Pop!_OS, Manjaro, EndeavourOS and CachyOS take their family's path. The
  [tracker](#tracker) says which ones have been tested. On an image-based system (Silverblue, Kinoite, Bazzite), run
  `setup.sh` in a Fedora `toolbox`, and start the game from it too: it uses the toolbox's FFmpeg (untested).
- **CPU:** x86-64 with AVX2.
- **GPU:** Vulkan 1.3 and mesh shaders, with an up-to-date driver (Mesa's RADV or ANV, or NVIDIA's): NVIDIA GeForce RTX 20
  series or newer, AMD Radeon RX 6000 series or newer, Intel Arc. A card without mesh shaders (GeForce GTX 10 series)
  gets a picture too, as an experiment: about half the frame rate, and some large rocks missing. On a PC with two GPUs,
  the game takes the discrete one; the Graphics tab's **GPU device** row, or `RX_VK_DEVICE=<n>` in `relink_env.txt`,
  chooses another.
- 8 GB of video memory recommended, 16 GB of RAM or more.
- About 60 GB free while it builds, and an internet connection for the packages and the downloads.

### Updating

`git pull`, then `./setup.sh --update`: the game is built again in the same folder, from the game files the folder keeps,
so your `.nup` is not needed again. Saves, settings and mods are kept.

### Where the files go

- **The game:** the folder you chose (`~/Games/ReLink` by default), with its settings, logs and caches. Your copy of the
  game is never changed.
- **Your saves:** `~/.local/share/relink` (`$XDG_DATA_HOME/relink`), outside the game folder, so a game folder built
  again, or a new one, finds them. A `user` folder left in a game folder by an older build is moved there at the next start.
- **The checkout:** `.relink/` (the Python environment, the downloads, the headers and your choices) and `work/` (the
  play profile).
- **The build files:** `~/.cache/relink-builder`. They are deleted once the game is ready, except the compiled objects
  and the translated code, kept for the next update (about 850 MB).
- **The menu entry:** `~/.local/share/applications/project-relink.desktop`.
- **To uninstall:** delete the game folder, `~/.cache/relink-builder`, the menu entry and the checkout. Your saves stay
  in `~/.local/share/relink` until you delete that too.

## Settings

In the game, **Insert** or **F1** opens the menu, in three tabs. **Graphics**: full screen, output and render
resolution, upscaler, sharpness, ultrawide, field of view, frame generation, V-Sync, HDR and the GPU device. **Gameplay**:
FPS counter, game speed, text speed, volume, audio output, microphone, item wheel, cycle items, the menu keys and the
cheats. **Controls**: mouse camera, dead zones, motion controls, rumble, layout preset, button prompts and your bindings.
The menu keeps them in `relink_options.ini` in the game folder. **F11** switches full screen, and **F12** saves a
screenshot: the game's picture at its output resolution, without the menu or the FPS counter, as a PNG in the game
folder's `screenshots` folder (a line over the game says where). These three keys can be changed in the Gameplay tab
(**Menu key**, **Screenshot key**, **Fullscreen key**: F1 to F12, Insert, Pause or Scroll Lock).

A few settings have no row in the menu. They go in `relink_env.txt` in the game folder, one `NAME=value` per line (a line
starting with `#` is a note), read when the game starts:

| Setting | In `relink_env.txt` |
|---|---|
| Frame rate unlocked, up to the display's refresh (60 by default) | `HOS_FPS_UNLOCKED=1`, and `HOS_FPS_MAX=<60-240>` for another ceiling |
| **30, smooth**: every frame held the same number of refreshes, for a PC that does not hold 60 | `HOS_FPS_CAP=30` (20 to 59) |
| The GPU, by the number `relink_log.txt` gives each device | `RX_VK_DEVICE=<n>` |

The game's language is in `language.txt` in the game folder (it lists the codes; change the line, save, start the game
again), or `./setup.sh --language <code>` at the build.

**30, smooth** in more detail: every frame stays on screen for the same number of refreshes (2 on a 60 or 120 Hz display),
with vsync, and the game waits for the display before it starts the next frame, so the 30 frames are even instead of
swinging between 16 and 50 ms. Game time follows the clock. On a 144 Hz display each frame is held 5 refreshes (28.8 fps).

**Upscaler**: what scales the 3D up to the screen. The game's own network by default. **NVIDIA DLSS / DLAA** on an RTX card
needs the game built with NVIDIA's DLSS SDK, downloaded from NVIDIA under NVIDIA's license: `setup.sh` does not offer that
yet (testing phase 5). **AMD FSR** is not available on Linux for now ([Known gaps](#known-gaps)).

**Controllers**: keyboard and mouse, and through SDL an Xbox pad, DualSense, DualShock 4, Switch Pro and others,
including the DualSense's gyroscope (the game's motion controls) and rumble. The mouse turns the camera after a click in
the game's window (Escape frees it). The **Mouse camera** row (Controls) chooses how: as the right stick, or "Native", one
to one as in a PC game. If the game has no sound, the **Audio output** row (Gameplay) can be set to Stereo; it applies
after a restart. The **Volume** row just above it sets the game's whole sound, music, effects and voices, from 0% (muted)
to 100%, heard at once and kept in `relink_options.ini`.

**Item wheel** (Gameplay, off by default): holding R or L shows the item row as a wheel, Twilight Princess style. Point at an
item with either stick (or the mouse) and let go: it is on ZR at once. The items are on pages of 8 slots, one set for child
Link and one for adult Link; Left and Right (or the mouse wheel) turn the page, Y takes an item up to put it in another slot,
B puts it back. The pages are kept in `wheel_layout.txt` beside `relink_options.ini`. The wheel shows the game's own icons,
names (in the game's language) and sounds, which every build takes from your game files into the `wheel` folder.
**Cycle items** (Gameplay, off by default): a tap of R or L changes the item on ZR without opening the row: Last used
swaps with the item that was on ZR before, whatever it is; Basic puts the next or the previous arrow, bottle or spell on
ZR; +Bombs the bombs too; +Tools the hookshot, hammer, slingshot and boomerang too. Holding R or L still opens the row
(or the wheel), a quarter of a second later than without it.
`HOS_ITEM_WHEEL=0` or `1` and `HOS_CYCLE_ITEMS=0` to `4` in `relink_env.txt` stand in for the two rows.

**Field of view** (Graphics, 70 to 150 %): the camera's angle in percent of the game's own; the culling follows it.
`HOS_FOV=<percent>` in `relink_env.txt` stands in for the row.

**Left / Right stick dead zone** (Controls, 0 to 50 %, 24 by default): raise it if Link walks or the camera turns on its
own (stick drift). The dead zone is round (a diagonal push near the centre is not cut on one axis) and what is past it
starts just past the game's own dead zone. `HOS_STICK_DEADZONE_L` / `_R=<percent>` stand in for the rows.

**HDR** (Graphics, applies after a restart): the game draws its own HDR picture, as it does on an HDR TV, and ReLink shows
it in HDR10. On Linux that needs a compositor with HDR turned on for that display (KDE Plasma 6, GNOME 48 or newer,
gamescope); it has not been tested yet (testing phase 5). The interface and menus are at the paper white, 203 nits by
default (`hdr_paper_white=<80 to 500>` in `relink_options.ini`).

**Travel** (on the Cheats page: the Gameplay tab's **Cheats** row, shown unless `HOS_OOT_CHEATS=0` in `relink_env.txt` hides it, and
Travel is that page's last row): a page of 190 places to go to, villages, dungeons' entrances, shops, warp points and story spots,
grouped by area, for Link's age (Tab or X shows the other age's: going there makes Link that age). Once you have opened the
page, each place gets a picture taken from your own game the first time Link stays there a few seconds with the menu closed
(in `teleport_pictures` in the game folder); Y or Backspace on the page takes a place's picture
again at the next stay there. Link arrives through the game's own map change, as when he walks in. The places' positions
and arrival events come from your game files at every build (`teleport_places.bin`, `nx2/teleport_places.py`).

**Button prompts** (Controls, Nintendo by default): the buttons the game's prompts show, Nintendo's, Xbox's (A, B, X, Y, LB,
RB, LT, RT, Menu, View) or PlayStation's (cross, circle, square, triangle, L1, R1, L2, R2, Options, Create). Each prompt
shows the button that presses it, so the letters follow the **Layout preset** and your own bindings: with the Nintendo
preset, the Switch's A is the right-hand button and shows Xbox's B. The labels are ReLink's own drawings, which every build
adds to a copy of your game's button font in the `prompts` folder. The three faded letters around the HUD's action
button, which are pictures and not letters of the font, follow too: the renderer puts ReLink's own labels in their place
(`prompts/keytex.bin`, made by every build), and so do the ocarina's note buttons (A, B, X, Y, L and R, pictures as well:
`prompts/ocarina.bin`, made by every build from your game's own six, with the Switch's letter taken out and ReLink's label
drawn in its place). It applies the next time the game starts. The font has one colour, so the prompts are not coloured.
A mod that replaces the button font wins over this row, and the faded letters and the ocarina's notes then stay the
Switch's too.
`HOS_BUTTON_PROMPTS=0`, `xbox` or `playstation` in `relink_env.txt` stands in for it.

## Testing on Linux

### Testing plan

Each phase starts once the one before it passes on that distribution. Phases 0 and 1 need no copy of the game and can
run in a container; phases 2 to 5 need your `.nup` and a real GPU.

| Phase | How | Passes when |
|---|---|---|
| **0. Setup** | `./setup.sh --no-build` | it ends on *Ready*: packages, Python environment, release files and PC checks all done |
| **1. Game-free build** | `./setup.sh --selftest` | it ends on *All passed*: `relink_vk.so` built as a player's build makes it, the host layer (`host/`, `host/posix`) compiled and linked against this distribution's libraries with no Windows call left undefined, and the game-free tests of `nx2/` |
| **2. Full build** | `./setup.sh` with your `.nup` | it ends on *Done*, and the game folder holds `relink`, `relink_vk.so`, `image.bin` and `romfs/`. Note the build's time and the PC's memory |
| **3. First start** | `~/Games/ReLink/relink` | the window opens, the shader preparation screen runs to its end, and the title screen shows. `relink_log.txt` names the GPU, has `vk:` lines and no fatal error. Checked under X11 and Wayland |
| **4. Play** | 30 minutes from a new save | keyboard and mouse, an Xbox pad, a DualSense or Switch Pro pad (SDL), sound (PipeWire), the movies (through FFmpeg), saving and loading, **Insert**, **F11** and **F12**, and the frame rate in Hyrule Field, Kakariko Village and the Market |
| **5. Extras** | per feature | NVIDIA DLSS with NVIDIA's Linux SDK, HDR on a compositor that has it (KDE Plasma 6, GNOME 48+, gamescope), RomFS and exefs mods, `--update` after a `git pull` |
| **6. Automation** | GitHub Actions | phase 1 runs in Ubuntu, Fedora and Arch containers on every push; later, a packaged build (AppImage) so that players need no compiler |

Phases 0 and 1 for a distribution you don't run, in a container (`podman`, or `docker` the same way), from the checkout.
For Arch, put `pacman -Syu --noconfirm &&` before `mkdir`:

```bash
podman run --rm -v "$PWD:/src:ro" docker.io/library/ubuntu:24.04 bash -c 'mkdir /build &&
  tar -C /src --exclude=./.relink --exclude=./work --exclude=./.env -cf - . | tar -C /build -xf - &&
  cd /build && ./setup.sh --selftest --yes'
```

### Tracker

✅ passed · ⚠️ passed with a known gap · 🟡 in progress · ❌ failing · ⬜ not tested yet

| Phase | Ubuntu / Debian | Fedora / Nobara | Arch | macOS ᵐ |
|---|---|---|---|---|
| 0. Setup | ✅ Ubuntu 24.04 ᶜ, Ubuntu 26.04 | ✅ Nobara 44, Fedora 44 ᶜ | ✅ Arch ᶜ, SteamOS 3.9.5 ᵈ | ✅ macOS 27.2 |
| 1. Game-free build | ✅ Ubuntu 24.04 ᶜ, Ubuntu 26.04 | ✅ Nobara 44, Fedora 44 ᶜ | ✅ Arch ᶜ, SteamOS 3.9.5 ᵈ | ✅ macOS 27.2 |
| 2. Full build | ⚠️ Ubuntu 24.04 ᶜᵖ, Ubuntu 26.04 ᵖ | ⚠️ Nobara 44 ᵖ | ✅ Arch ᶜ | ✅ macOS 27.2 |
| 3. First start | ✅ Ubuntu 26.04 | ✅ Nobara 44 | ⬜ | ❌ macOS 27.2 |
| 4. Play | 🟡 Ubuntu 26.04 | ✅ Nobara 44 | ⬜ | ⬜ |
| 5. Extras | ⚠️ Ubuntu 26.04 | ✅ Nobara 44 | ⬜ | ⬜ |
| 6. Automation | 🟡 `.github/workflows/linux.yml` | ✅ `.github/workflows/linux.yml` | ✅ `.github/workflows/linux.yml` | ⬜ |

Phases 3 and 4 by GPU driver:

| Driver | X11 | Wayland |
|---|---|---|
| NVIDIA (proprietary) | 3 ✅ (warm start 0.3 s, fifo, 60 fps) | 3 ✅ · 4 ✅ (Nobara 44, KDE Plasma, RTX 5070, driver 620.70.06; cold prep 456.4 s, warm 0.3 s, 37 min playtest 60 fps) |
| AMD (Mesa RADV) | 3 ✅ (Radeon 880M, Mesa 27.0.0-devel, 60 fps) | 3 ✅ (cold prep 409.8 s, warm 3.9 s, dma-bufs, 60 fps) |
| Intel (Mesa ANV) | 3 ✅ (HD 520 SKL GT2, Mesa 26.0.8, no mesh shaders; warm 33.4 s, title 15–32 fps) | 3 ✅ · 4 🟡 (Ubuntu 26.04.1, GNOME Wayland, HD 520 SKL GT2, Mesa 26.0.8, dma-bufs; cold prep 1194.5 s, warm 33.4 s) |

Checked on 2026-11-29 to 2026-12-01, on a laptop with a Ryzen AI 9 365 (Radeon 880M) and an RTX 5070, running Nobara 44. ᶜ: in a
rootless podman container of that distribution, on the same laptop (no GPU inside, which phases 0 and 1 do not need).
ᵖ: built without the play profile (see [Known gaps](#known-gaps)). ᵐ: on the `macos` branch, on a MacBook with an Apple
A18 Pro (6 cores, 8 GB, 16 KB pages), macOS 27.2.1, with the KosmicKrisp Vulkan driver.

ᵈ: on a Steam Deck (SteamOS 3.9.5, build 20261023.100), in a rootless podman Arch Linux container, not on SteamOS's own
packages, at `a3d4d47` on 2026-11-29: clang 23.1.5, FFmpeg's libavcodec 63.24.100, Python 3.14.10, Mesa 26.3.1, the play
profile readable. Setup found the GPU (`AMD Custom GPU 0405 (RADV VANGOGH)`) and warned about the memory (14 GB, 16 GB
recommended); the self-test ended on *All passed* (23 tests passed, `test_mem_gate` skipped as Windows only). Phases 2
and up have not been run on a Deck.

**Full builds in containers (phase 2, ᶜ):** the whole game built from the tester's own `.nup` in a fresh Ubuntu 24.04 and a
fresh Arch container, each with nothing but `./setup.sh --yes --nup <file>` (it installed every package itself), on the
same laptop under `nice`: Ubuntu in 26 min 37 s (21 min 54 s compiling, without the play profile), Arch in 27 min 34 s
(19 min 35 s compiling, with it), no file failing on either. A container has no GPU, so their phase 3 waits for a real
install.

**macOS so far:**

- **Phases 0 and 1:** `./setup.sh --selftest` passes (`relink_vk.dylib`, the host layer linked, the game-free tests).
  `scripts/linux/vk_probe.py` (on the `macos` branch) opened a window, presented through KosmicKrisp at 60 Hz and
  imported the game's memory for the GPU directly; it passes on Nobara too.
- **Phase 2:** the whole game built from the `.nup` in 34 min 28 s (31 min 15 s compiling, about 1.5 compilers at a
  time under the memory gate on 8 GB, with the play profile), no file failing; then `./setup.sh --update` built it
  again through `setup.sh` in 24 min 13 s. `relink` is a 347 MB arm64 executable linking only macOS's libraries and
  Homebrew's FFmpeg.
- **Phase 3, failing:** the game boots on KosmicKrisp but shows no picture. Apple's Metal compiler runs out of memory on
  some shaders on this 8 GB Mac, the shader preparation is far too slow, and one start stopped with threads
  starved. Testing on this Mac has ended and moves to a bigger one. What was measured, what is only suspected, and the
  next steps are in [docs/macos-port.md](docs/macos-port.md).

Phases 2 to 4 on Nobara 44, in a KDE Plasma (Wayland) session:

- **Build:** 35 min 26 s, of which 26 min 30 s compiling (20 compilers at once, 30 GB of RAM), with no file failing. An
  incremental `./setup.sh --update` (with `RELINK_KEEP_BUILD_FILES=1`) rebuilt in 2 min 11 s (12 s compiling) without
  invalidating the 7.4 GB shader cache.
- **First start:**
  - **NVIDIA RTX 5070 (driver 620.70.06):** selected over the Radeon 880M (mesh shaders, Auto output 2560x1440). Full
    uninterrupted cold first start from an empty game cache and empty NVIDIA GLCache completed under Wayland in 456.4 s
    (38,809 shader programs in 294.4 s, 46,605 new, 62 failed, 10,337 stage libraries; 9,345 predicted pipelines in
    92.7 s; 8,185 pipeline notes warmed in 66.9 s; 6.4 GiB `relink_programs.bin` + 970 MB GLCache). Subsequent warm
    starts take 0.3 s (`precompile`: 1,295 compute pipelines in ~240 ms) and reach 60.0 fps on both Wayland (mailbox)
    and X11 (`SDL_VIDEO_DRIVER=x11`, fifo). Clean window-close cancellation during cold prep also verified (0.67 s, no
    leftover `.warming` marker).
  - **AMD Radeon 880M (RADV STRIX1, Mesa 27.0.0-devel, `RX_VK_DEVICE=0`):** full cold shader preparation completed to
    the end under Wayland in 409.8 s (38,809 programs, 131 failed, 10,099 stage libraries); warm start took 3.9 s. Zero-copy
    `/dev/udmabuf` pool imports work on memory type 5, and both Wayland and X11 reach 60.0 fps on the title screen.
- **Play (phase 4):** 37 min 41 sec interactive playtest on 2026-12-01 (Kokiri Forest and Inside the Deku Tree, 126,360
  frames, clean exit, 0 crashes, 0 GPU device lost) verified near-locked 60 fps with the built-in upscaler (median 60.0
  fps, GPU time 7.6 ms median), DualSense via SDL (buttons/sticks and rumble), PipeWire stereo audio (`s16le 2ch
  48000Hz`), FFmpeg AV1 1920x1080 movies (`Dm_Title_0005.webm`, `Dm_Kokiri_0000.webm`), saving and loading (`slot_00`–`slot_05`
  in `~/.local/share/relink/save/`), Insert menu, physical **F12** 2560x1440 PNG screenshot, interactive window resizing
  (1280x720 to 1971x1105), 1x frame interpolation, and DLSS Preset M. Follow-up issues filed: compute cache-probe false
  error (#2), DLSS Preset M GPU/VRAM overhead vs built-in upscaler (#3), occasional runtime pipeline compilation hitches
  and 1–2 brief character/item glow-then-revert glitches (#4), and remaining interactive checks (Hyrule Field / Kakariko /
  Market, physical **F11** fullscreen, gyro focus, Xbox pad, keyboard/mouse/item wheel: #5). Phase 6 GitHub Actions Phase 1
  self-test verified passing on `fedora-44` and `archlinux` (Ubuntu `apt-get` mirror retry resilience tracked in #6).
- **Extras (phase 5):**
  - **NVIDIA DLSS / DLAA:** `scripts/ngx_sdk.py --platform linux` (SDK v310.9.16), `RELINK_NGX_SDK` linking, and live
    runtime evaluation via system `libnvidia-ngx.so.1` + `libnvidia-ngx-dlss.so.310.9.16` verified on RTX 5070 Wayland
    in 3D Kokiri Forest (2560x1440, Preset K, actor motion vectors and see-through mask active, 60.4 fps).
  - **RomFS and exefs mods:** `nx2/test_exefs_mods.py` (27/27 pass), build-time `.pchtxt` patching of `main` via
    `nx2/exefs_mods.py`, exact C/Python FNV-1a hash matching (`host/mods_exefs.c`), `-` disabled prefixes, and live
    RomFS file override (`Event/Movie/Dm_Title_0005.webm`) all verified.
  - **HDR10 (`RX_VK_HDR=1`):** verified on KDE Plasma 6 Wayland with a hardware HDR + Wide Color Gamut display
    (HDMI-A-1, 3440x1440@100Hz, scale 0.9): NVIDIA's Wayland WSI negotiates `wp_color_management_v1` with BT.2020
    primaries (`primaries_named=6`) and ST 2084 PQ (`tf_named=11`), the game switches into native HDR10
    (`QueryDisplayHdrStatus -> on`, 1000 nits, 203 nits paper white) at 60 fps, and tonemapped F12 screenshots are clean.
  - **`--update`:** verified (2 min 11 s incremental rebuild, shader cache preserved).

Phases 0 to 5 on Ubuntu 26.04.1 LTS (Resolute Raccoon, Linux 7.0.0, GNOME Wayland), on a ThinkPad with an Intel Core i5-6300U (4 threads, 18 GB RAM) and Intel HD Graphics 520 (SKL GT2, Mesa 26.0.8 ANV, no mesh shaders):

- **Setup & self-test (phases 0 and 1):** `./setup.sh --no-build` and `./setup.sh --selftest` both passed (`relink_vk.so` 7 MB in 364 s, 44 host sources linked, 22/22 game-free tests passed, 2 skipped).
- **Build (phase 2):** full build from `.nup` completed in 2 h 25 min 44 s (2 h 20 min 12 s compiling, 0 failed, without the play profile). Incremental `./setup.sh --update` (with `RELINK_KEEP_BUILD_FILES=1`) rebuilt in 5 min 28 s (42 s compiling) while preserving saves and the 6.7 GB `relink_programs.bin` shader cache.
- **First start (phase 3):** Intel Mesa ANV (`VK_DRIVER_ID_INTEL_OPEN_SOURCE_MESA`), non-mesh-shader compute fallback (issue 640), zero-copy `/dev/udmabuf` pool imports, and both Wayland (1600x900 mailbox) and X11 (`SDL_VIDEO_DRIVER=x11`, 1280x720 mailbox) verified. Cold shader preparation (38,809 programs) completed in 1194.5 s; warm starts take 33.4 s and render the 3D title screen cleanly (15–32 fps on title/intro).
- **Play & extras (phases 4 and 5):** PipeWire 1.6.2 stereo audio + 48 kHz Opus voice decoding, FFmpeg 62.11.100 AV1 1920x1080 intro movies, `~/.local/share/relink` save mounting, live RomFS mod override, `nx2/test_exefs_mods.py` (27/27), and `./setup.sh --update` verified. Hardware-dependent items not applicable on this laptop: NVIDIA DLSS, HDR10 (SDR panel), and physical gamepads; interactive gameplay/hotkeys left for manual play.

The compilers and FFmpeg the rows were built with:

| | clang | FFmpeg (libavcodec) | Python | Play profile |
|---|---|---|---|---|
| Ubuntu 24.04 | 18.1.3 | 60.31 | 3.12 | not readable (built without it) |
| Ubuntu 26.04 | 21.1.8 | 62.11 | 3.14 | not readable (built without it) |
| Nobara 44, Fedora 44 | 22.1.8 | 62.28 | 3.14 | not readable (built without it) |
| Arch | 23.1.5 | 63.24 | 3.14 | readable |
| macOS 27.2 | 23.1.6 (Homebrew's LLVM) | FFmpeg 9.1 | 3.13 | readable |

### Known gaps

- **The play profile is not read by clang 22 and older.** The release made it with LLVM 23, and an older clang cannot
  read that format, so the build goes on without it (it says *this compiler cannot read the play profile*). The game
  works, a little slower in play; phase 4 measures by how much. A clang of LLVM 23 or newer reads it.
- **AMD FSR needs AMD's FidelityFX runtime built for Linux** (`libamd_fidelityfx_vk.so` in the game folder, or
  `RX_VK_FSR_LIB=<path>`). `setup.sh` has no Linux build of it to download, so the FSR rows
  say FSR is not available. The game's own upscaler remains, and so does DLSS with NVIDIA's SDK.
- **No launcher.** Upstream's launcher does not run on Linux: [Settings](#settings) says where each of its settings goes,
  and updates are `git pull` and `./setup.sh --update`.
- **Developer tests that need the game** are left out of phase 1: `test_insn` and `test_leaf` (the game's exefs,
  `OOT_DUMP`), `test_button_glyphs`, `test_ocarina_tex` and `test_prompt_tex` (`--romfs`) run in phase 2. `test_dll` and
  `test_import_windows` test upstream's own build and do not apply here.

Fixed in this fork so far:

- Cold shader preparation on Intel Mesa ANV (`VK_DRIVER_ID_INTEL_OPEN_SOURCE_MESA`, e.g. Skylake HD 520 on Mesa 26.0.8)
  stalled for tens of minutes on single compute shaders and triggered the Linux OOM killer on an 18 GB + 8 GB swap host
  while eagerly compiling up to 64 texture variants per seed compute shader (`warm_cs` in `gpu/vk/vk_draw.cpp`). Eager
  compute-variant warming is now skipped by default on Intel Mesa ANV (`RX_VK_WARM_COMPUTE=1` to force); `precompile_run`
  still warms the shipped compute list with its stall guard, and play builds the rest on demand.
- `relink_vk.so` did not compile on Linux at 0.7.9.4: `gpu/vk/vk_draw.cpp` reads the free memory through the Windows call
  `GlobalMemoryStatusEx`. The POSIX layer has it now (`host/posix/win32_posix.c`, from `/proc/meminfo`: RAM and swap,
  or the kernel's own commit limit under strict overcommit).
- `nx2/test_vk_linux_presentation.py` looked for the Linux FSR loader where it was before 0.7.9.3, and
  `nx2/test_pgo_rt_linux.py` for the end of the Linux link where it was before issue 177. Both pass again.
- Linux hotkeys, input and display (`host/rx_backend.c`, `host/posix/display_sdl.c`, `host/hos_sdl.c`, `gpu/vk/vk_menu.cpp`,
  `host/nn_applet.c`): wired `take_key_press` on POSIX so **F12** screenshots and menu key latching work; honored the
  custom fullscreen hotkey (`HOS_OPT_KEY_FULLSCREEN`); added Scroll Lock, Mouse 4/5 (`VK_XBUTTON1`/`VK_XBUTTON2`), item
  wheel mouse controls (`hos_wheel_mouse_open`/`hos_wheel_pointer`/`hos_mouse_wheel_take`), SDL video driver logging, and
  screen-height detection (`GetSystemMetrics(SM_CYSCREEN)`) for Auto output resolution.
- Linux Vulkan dma-buf fallback and clean prep cancellation (`gpu/vk/vk_memory.cpp`, `gpu/vk/vk_draw.cpp`): probe allowed
  `/dev/udmabuf` memory types against `req.memoryTypeBits` and cleanly fall back once to `VK_EXT_external_memory_host` on
  drivers that reject device-address udmabufs (NVIDIA 620.70.06) while keeping zero-copy dma-bufs on RADV; check
  `prepare_stopped()` inside compute warming, graphics library building and `state_list_prepare` so closing during shader
  preparation stops in under a second instead of hitting the 10 s timeout.
- Linux memory and filesystem (`host/mouse_native.c`, `host/nn_fs.c`): use `mincore()` in `pages_in_use()` so native
  mouse camera scanning checks only resident `memfd` pages instead of faulting the entire 6.9 GB heap; split on both `/`
  and `\` in `make_dirs()`.
- HDR10 F12 screenshots and Linux DLSS log (`gpu/vk/vk_replay.cpp`, `gpu/vk/vk_dlss.cpp`): use `vkCmdCopyImage` instead
  of `vkCmdBlitImage` in `screenshot_capture()` when `s.hdr && must_sample` (an `RGBA8` Vulkan image holding the game's
  `A2B10G10R10` PQ window texture), fixing 1-in-3 rainbow-corrupted HDR screenshots; log `libnvidia-ngx-dlssg.so` rather
  than `nvngx_dlssg.dll` on Linux.

### Reporting a result

Open an issue on this fork with the phase, your distribution and version, your GPU and its driver, and the log of
that phase: `.relink/selftest/selftest-report.txt` (phases 0 and 1: it lists the distribution, compiler and GPU),
`~/Games/ReLink/relink_build.log` (phase 2) or `~/Games/ReLink/relink_log.txt` (phases 3 to 5). A pass is worth
reporting too: it fills a cell of the tracker. The game writes `relink_log.txt` when it is started from its icon or menu
entry; started from a terminal, it logs to the terminal instead, so start it as
`~/Games/ReLink/relink 2> ~/Games/ReLink/relink_log.txt` to keep the file.

## macOS

In progress on the `macos` branch, for Apple Silicon. It builds the whole game, but does not show a picture yet. Where it
stands, and what to do on the next Mac: [docs/macos-port.md](docs/macos-port.md).

## Black cliffs, blurry rocks, missing models, a slow adult Link: check your dump

Some dumps hold damaged texture files: their first kilobytes are zeros, as the dumper read them. Which files, and how
many, differs from one dump to another (ours has 3 of 20,667). The game cannot read such a file, and what it does then
depends on what the file was:

- a piece of an area's baked lighting (`RBake_Scene_...`): everything it lights is drawn **black** (a whole cliff side);
- a texture of a model: the model **never finishes loading**. Rocks and walls are missing and the smooth, blurry ground
  under them shows instead; and the game loads the model again and again for ever, which keeps more than one CPU core
  busy (the fairy fountains as an adult: frames lost everywhere).

Every build checks the dump and writes a small mod, `mods/00-dump-repair` in the game folder, that stands in for every
damaged texture it finds. A stand-in is an intact relative of the same kind and size from your own files, under the
damaged file's name: the same piece of lighting of the other age (child for adult), or the nearest texture of the same
family. It is a relative, not the real texture: lighting from the other age can be a little off, and a piece whose
relative has another layout stays partly dark. `mods/00-dump-repair/README.txt` lists what was damaged, what stands in
for it, and what has no stand-in. Only a new dump of the game brings the real files back.

Two tools in this repository do it by hand, from your own files (nothing of the game is in them), with the Python
environment `setup.sh` made:

```bash
.relink/venv/bin/python -I tools/dump_check.py ~/Games/ReLink/romfs/Tex
.relink/venv/bin/python -I tools/dump_repair.py ~/Games/ReLink/romfs ~/Games/ReLink/mods/00-dump-repair
```

The first counts the damaged files; the second writes the mod, and needs no rebuild: the game reads mods when it starts.

## Mods

RomFS mods go in `mods/<name>/romfs/...` in the game folder, with the same paths as the game's. The log
(`relink_log.txt`) names each mod it reads. A mod may sit deeper, as emulators keep them (`mods/contents/<title id>/<name>`),
a folder whose name starts with `-` or `_` is off, and when two mods have the same file the one whose path sorts last wins
(name them `01-...`, `02-...`).

Patches of the game's code go in `mods/<name>/exefs/`, in the two formats emulators read:

- `<build id>.ips`, IPS32 or IPS, applied to the module whose build id is the file's name (the game's `main` is
  `E0F3CCFAF50065AE4EA01EB5AEB13B1A45DA3348`);
- `*.pchtxt`, the text patches that name their module with `@nsobid-<build id>` (with `@flag offset_shift`, `@enabled`,
  `@disabled`, `@stop`, `@flag be`, comments, hex values and `"strings"`).

ReLink translates the game's code when it builds the game, so these patches are applied then, to a copy of the code before
it is translated: **after adding, changing or removing one, build the game again** with `./setup.sh --update` (the game
says *Exefs mods changed since the last build* at its start). Your own copy of the game is never changed.
`relink_exefs_mods.txt` in the game folder lists what the last build applied or left out, and why.

- Patches made for another version of the game (another build id) are left out, and so is a patch that writes outside the
  module's code and data. When two mods write different bytes at the same place, the one whose path sorts last wins.
- Not supported: replacement module files (a whole `main` or `subsdk` in `exefs`), and patches of `rtld`.
- Code a patch adds in unused space of the code ("code caves") is translated when the game's code branches to it (`b`,
  `bl`, conditional branches), or when a pointer in the data or an `adr`/`adrp` outside the game's own functions holds its
  address; code reached only through a pointer made some other way is not, and the build says so (*not translated* in
  `relink_exefs_mods.txt`).
- A patch changes the translated code, so one of ReLink's own fixes or options in the same function may not apply any more:
  the build says which (*warning* lines), and stops with a message naming the patch when it is in the way of the output
  resolution, which cannot be half applied. Where a patch changes one of the two game functions ReLink runs natively (its
  zstd decoding and its name searches), the native version is left out and the patched code runs; a patch of a system
  function ReLink provides itself (`nn::` services, the graphics driver) has no effect. The build lists both.

## Build from source

For developers. `setup.sh` runs `nx2/make_game.py`, and you can run it yourself once `setup.sh --no-build` has made the
Python environment and downloaded the headers. Run it from the checkout's root:

```bash
export RX_CPM="$PWD/.relink/cpm"
.relink/venv/bin/python -I nx2/make_game.py --game ~/Downloads/your-game.nup --out ~/Games/ReLink --language en-US
```

`--game <path>` takes a `.nup` or a folder holding `exefs` and `romfs` (or give `--nup`, or `--romfs` with `--exefs`).
`--check` only checks the game's version. `--update <folder>` builds a folder again. `--log <file>` keeps the output.
`RELINK_JOBS=<n>` limits how many files compile at once. `RELINK_KEEP_BUILD_FILES=1` keeps the translated code and every
compiled object in `~/.cache/relink-builder`, for quick rebuilds.

The game-free checks are `./setup.sh --selftest` (`scripts/linux/selftest.py`). The Vulkan back end alone, with no game:

```bash
RX_VK_ONLY=1 RX_RELEASE=1 RX_CPM="$PWD/.relink/cpm" OOT_WORK=/tmp/relink-vk \
  .relink/venv/bin/python -I nx2/build.py --standalone --jobs "$(nproc)"
```

The Linux pieces of this fork: `setup.sh`, `scripts/linux/` (the release files, the self-test, the Python requirements)
and `host/posix/`, which stands in for the Windows calls the code makes.

### How it works

1. `nx2/lift.py` translates the game's ARM64 code to C.
2. `nx2/build.py` compiles that C together with `host/`, which plays the part of the console's system. On Linux,
   `host/posix/` stands in for the Windows calls of `host/` and `gpu/vk/`, and SDL gives the window, sound and controllers.
3. `host/nvn_native.c` records the game's graphics calls, and `gpu/vk/` replays them on Vulkan.

---

## License

Project ReLink is free software under the [GNU General Public License, version 3 or later](LICENSE) (GPL-3.0-or-later).

ReLink-LinuxMac (formerly ProjectReLink-Linux) is a modified version of [Project ReLink](https://github.com/pixl27/ProjectReLink)
by pixl27, under the same license. Its changes, the Linux and macOS support, were made in November 2026.

Project ReLink is a modified version of [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot), which is itself a fork
of [Hookshot](https://github.com/NotRexed/Hookshot) by NotRexed; both are released under the GPL-3.0-or-later. ReLink's
changes to their code were made in November 2026.

    Hookshot: Copyright (C) 2026 NotRexed and the Hookshot contributors
    Longshot: Copyright (C) 2026 the Longshot contributors

Through them it also includes code from other projects under the GPL (Eden, suyu, TOTKPort's renderer) and parts under
licenses that work with the GPL (Sirit, the Vulkan Memory Allocator, SDL, Opus, stb, zbic, the a64-kit tools, and AMD FidelityFX's FSR library shipped with its license); each
keeps its copyright notices and license in its files and folders. The same notices are in [NOTICE.md](NOTICE.md), which
every release ships.

Project ReLink is an unofficial fan project, not affiliated with or endorsed by Nintendo. The Legend of Zelda and Ocarina
of Time are trademarks of Nintendo.
