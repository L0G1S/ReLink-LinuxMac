# ReLink-LinuxMac

**Linux (and in-progress macOS) port of [Project ReLink](https://github.com/pixl27/ProjectReLink)** — an unofficial static recompilation of *The Legend of Zelda: Ocarina of Time* (Switch 2 remake) into a native desktop executable, with no emulator.

This fork adds one-script Linux installation (`setup.sh`), a POSIX/SDL host layer (`host/posix/`), Linux Vulkan/Wayland/X11/PipeWire/DLSS/HDR10 support, a game-free self-test and multi-distro CI, and ongoing Apple Silicon macOS porting (`macos` branch).

- **No game files are in this repository.** You build the game locally from your own copy.
- **Fork issues and test reports:** [L0G1S/ReLink-LinuxMac/issues](https://github.com/L0G1S/ReLink-LinuxMac/issues) (see [Reporting a result](#reporting-a-result)).
- **Original upstream documentation:** [docs/upstream-readme.md](docs/upstream-readme.md) covers the Windows launcher, the full in-game Settings reference (item wheel, Travel/Cheats, button prompts, 30 smooth), dump texture repair, RomFS/exefs mods, and upstream benchmarks.

## Install and play on Linux

### Game version required

`setup.sh` checks your copy before building and accepts either a `.nup` file or a folder containing `exefs` and `romfs`:

| Field | Value |
|---|---|
| Program | `0400486024DEC000` |
| Update | v131072 |
| Build | `e0f3ccfa` |

### Quick start

```bash
git clone https://github.com/L0G1S/ReLink-LinuxMac.git
cd ReLink-LinuxMac
./setup.sh
```

Run as your normal user (`setup.sh` only calls `sudo` for missing system packages). It installs distro packages (clang, lld, libc++/libstdc++ static archive, Python venv, FFmpeg dev libs, SDL, Vulkan loader/tools), creates `.relink/venv`, downloads the matching upstream release headers/play profile (~25 MB, SHA-256 verified, no game data), checks your hardware, builds the game into `~/Games/ReLink` (10–45 min, ~60 GB free during build), and optionally creates a desktop menu entry.

Start the game with `~/Games/ReLink/relink` or the **Project ReLink** desktop entry.

| `setup.sh` option | What it does |
|---|---|
| `--nup <path>`, `--out <dir>`, `--language <code>` | Pre-fill prompts |
| `-y`, `--yes` | Non-interactive (accept defaults and install missing packages) |
| `--jobs <n>` | Limit parallel compiler jobs (useful on lower-RAM systems) |
| `--skip-deps` | Skip package installation (still verifies dependencies) |
| `--no-build` | Stop after setup and hardware checks (phase 0) |
| `--selftest` | Build and test everything that needs no game files (phase 1) |
| `--update` | Rebuild the last game folder from this checkout (preserves saves, settings, mods, and compatible shader cache) |
| `--print-deps` | Print this distribution's package list |

> **First start:** The first launch prepares shaders, driver graphics pipelines, and compute pipelines (several minutes once, with a progress screen). Let it finish so gameplay avoids compilation stutter; subsequent starts take under a second to a few seconds depending on GPU.

![The first start: the night ends as the game gets ready](docs/loading.png)

### Updating

```bash
git pull
RELINK_KEEP_BUILD_FILES=1 ./setup.sh --update
```

Rebuilds in place from the game files already in your game folder (`.nup` is not needed again) while keeping saves, settings, mods, and cached build objects in `~/.cache/relink-builder`.

### System requirements

- **Linux:** Debian/Ubuntu, Fedora/Nobara, or Arch family (detected via `/etc/os-release`; immutable systems like Silverblue/Kinoite/Bazzite should run inside a Fedora `toolbox`, untested).
- **CPU:** x86-64 with AVX2.
- **GPU:** Vulkan 1.3 with an up-to-date driver (NVIDIA proprietary, Mesa RADV, or Mesa ANV). Mesh shaders recommended (RTX 20+, RX 6000+, Intel Arc); GPUs without mesh shaders fall back to compute (slower). On dual-GPU laptops, the discrete GPU is chosen automatically (`RX_VK_DEVICE=<n>` overrides it).
- **Memory & disk:** 8 GB VRAM recommended, 16 GB+ RAM, ~60 GB free during build.

### File locations

- **Game folder:** `~/Games/ReLink` (default) — executable, `relink_vk.so`, `relink_options.ini`, `relink_env.txt`, `language.txt`, `mods/`, `screenshots/`, logs, and shader caches.
- **Saves:** `~/.local/share/relink` (`$XDG_DATA_HOME/relink`), preserved across rebuilds.
- **Checkout caches:** `.relink/` (Python venv, downloads, headers) and `work/` (play profile).
- **Incremental build cache:** `~/.cache/relink-builder` (~850 MB kept for fast `--update` rebuilds).
- **Desktop entry:** `~/.local/share/applications/project-relink.desktop`.

## Linux configuration quick notes

- **In-game menu & hotkeys:** **Insert** or **F1** opens the menu (Graphics, Gameplay, Controls; saved to `relink_options.ini`). **F11** toggles fullscreen; **F12** saves a PNG to `screenshots/`.
- **Environment overrides (`relink_env.txt` beside `relink`):**
  - `HOS_FPS_UNLOCKED=1` / `HOS_FPS_MAX=<60-240>` — unlock frame rate
  - `HOS_FPS_CAP=<20-59>` — smooth paced cap (e.g. `30`)
  - `RX_VK_DEVICE=<n>` — pick GPU by index from `relink_log.txt`
- **Controllers & audio:** SDL handles keyboard/mouse, DualSense (with gyro and rumble), DualShock 4, Switch Pro, and Xbox pads. Audio routes through PipeWire/PulseAudio via SDL.
- **HDR10 & NVIDIA DLSS:** HDR10 (`RX_VK_HDR=1` or Graphics -> HDR) works on Wayland compositors with HDR enabled (KDE Plasma 6 verified). NVIDIA DLSS/DLAA requires building against NVIDIA's Linux NGX SDK (`scripts/ngx_sdk.py --platform linux`, `RELINK_NGX_SDK`).
- **Mods & dump repair:** Put RomFS mods in `mods/<name>/romfs/` and exefs patches (`*.ips` / `*.pchtxt`) in `mods/<name>/exefs/` (rebuild with `./setup.sh --update` after exefs changes). Every build automatically checks for damaged dump textures into `mods/00-dump-repair`. See [docs/upstream-readme.md](docs/upstream-readme.md) for the full Settings, Dump repair, and Mods documentation.

## Testing on Linux

### Testing phases

Phases 0 and 1 require no game files and run in containers; phases 2–5 require your `.nup` and a real GPU.

| Phase | How | Passes when |
|---|---|---|
| **0. Setup** | `./setup.sh --no-build` | Ends on *Ready*: packages, venv, release files, and hardware checks succeed |
| **1. Game-free build** | `./setup.sh --selftest` | Ends on *All passed*: `relink_vk.so` builds, `host/` + `host/posix/` link cleanly, and game-free `nx2/` tests pass |
| **2. Full build** | `./setup.sh` with `.nup` | Ends on *Done* with `relink`, `relink_vk.so`, `image.bin`, and `romfs/` |
| **3. First start** | `~/Games/ReLink/relink` | Window opens, cold shader prep completes, title screen renders under X11 and Wayland |
| **4. Play** | Extended play from save | Controllers/KB+M, PipeWire audio, FFmpeg movies, save/load, Insert/F11/F12, steady frame pacing |
| **5. Extras** | Per feature | NVIDIA DLSS (Linux NGX SDK), Wayland HDR10, RomFS/exefs mods, `--update` |
| **6. Automation** | GitHub Actions | Phase 1 runs green in Ubuntu, Fedora, and Arch containers on push/PR |

Run phases 0 and 1 for another distro in a container (`podman` or `docker`; prepend `pacman -Syu --noconfirm &&` for Arch):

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

Checked 2026-11-29 to 2026-12-01. ᶜ: rootless podman container (no GPU). ᵖ: built without the LLVM 23 play profile (see [Known gaps](#known-gaps)). ᵈ: Steam Deck (SteamOS 3.9.5) inside a rootless podman Arch container at `a3d4d47` (23 tests passed). ᵐ: `macos` branch on Apple A18 Pro (8 GB, macOS 27.2.1, KosmicKrisp); see [docs/macos-port.md](docs/macos-port.md).

#### Verified results

**Nobara 44 (Ryzen AI 9 365 / Radeon 880M + RTX 5070 Laptop, KDE Plasma 6 Wayland):**

- **Build (phase 2):** 35 min 26 s cold (26 min 30 s compiling, 20 jobs, 0 failed); incremental `--update` with `RELINK_KEEP_BUILD_FILES=1` in 2 min 11 s (12 s compiling, 7.4 GB shader cache preserved).
- **First start (phase 3):**
  - *NVIDIA RTX 5070 (driver 620.70.06):* uninterrupted cold start from empty game cache + empty NVIDIA GLCache in 456.4 s (38,809 programs, 10,337 stage libraries, 9,345 predicted pipelines, 8,185 warmed notes); warm starts take 0.3 s and hit 60.0 fps on Wayland (mailbox) and X11 (fifo). Clean window-close cancellation during cold prep verified (0.67 s, no leftover `.warming`).
  - *AMD Radeon 880M (RADV STRIX1, Mesa 27.0.0-devel, `RX_VK_DEVICE=0`):* cold prep in 409.8 s; warm start 3.9 s; zero-copy `/dev/udmabuf` imports on memory type 5; 60.0 fps on Wayland and X11.
- **Play (phase 4):** 37 min 41 sec playtest on 2026-12-01 (Kokiri Forest and Inside the Deku Tree, 126,360 frames, clean exit, 0 crashes, 0 GPU device lost) verified near-locked 60 fps with the built-in upscaler (median 60.0 fps, GPU time 7.6 ms median), DualSense via SDL (buttons/sticks + rumble), PipeWire stereo audio (`s16le 2ch 48000Hz`), FFmpeg AV1 1920x1080 movies (`Dm_Title_0005.webm`, `Dm_Kokiri_0000.webm`), saving/loading (`slot_00`–`slot_05` in `~/.local/share/relink/save/`), Insert menu, physical **F12** 2560x1440 screenshot, interactive window resizing (1280x720 to 1971x1105), 1x frame interpolation, and DLSS Preset M. Follow-up work items tracked in [#2](https://github.com/L0G1S/ReLink-LinuxMac/issues/2), [#3](https://github.com/L0G1S/ReLink-LinuxMac/issues/3), [#4](https://github.com/L0G1S/ReLink-LinuxMac/issues/4), and [#5](https://github.com/L0G1S/ReLink-LinuxMac/issues/5).
- **Extras (phase 5):** NVIDIA DLSS/DLAA via Linux NGX SDK v310.9.16 (`scripts/ngx_sdk.py --platform linux`, 60.4 fps Preset K in Kokiri Forest); RomFS + exefs mods (`nx2/test_exefs_mods.py` 27/27, live `.pchtxt` patching & RomFS override); hardware HDR10 + WCG on KDE Plasma 6 Wayland (HDMI-A-1, BT.2020 + ST 2084 PQ via `wp_color_management_v1`, 1000 nits / 203 nits paper white, clean tonemapped F12 screenshots); `--update` verified.
- **Automation (phase 6):** GitHub Actions Phase 1 self-test verified passing on `fedora-44` and `archlinux` (Ubuntu `apt-get` mirror retry resilience tracked in [#6](https://github.com/L0G1S/ReLink-LinuxMac/issues/6)).

**Ubuntu 26.04.1 LTS (ThinkPad, i5-6300U, 18 GB RAM, Intel HD Graphics 520 SKL GT2, Mesa 26.0.8 ANV, GNOME Wayland):**

- **Phases 0–2:** `./setup.sh --no-build` and `--selftest` passed; full build in 2 h 25 min 44 s (0 failed, without play profile); incremental `--update` in 5 min 28 s preserving the 6.7 GB shader cache.
- **Phases 3–5:** Non-mesh-shader compute fallback + zero-copy `/dev/udmabuf` verified on Wayland and X11; cold prep 1194.5 s, warm start 33.4 s (15–32 fps title screen). PipeWire stereo audio + Opus voice decoding, FFmpeg AV1 movies, save mounting, RomFS/exefs mods, and `--update` verified (no NVIDIA/HDR/gamepad hardware on this laptop).

**Container builds (phase 2, ᶜ):** Fresh Ubuntu 24.04 (26 min 37 s, without play profile) and Arch Linux (27 min 34 s, with play profile) containers built cleanly with `./setup.sh --yes --nup <file>`.

**Toolchains tested:**

| Distro | clang | FFmpeg (`libavcodec`) | Python | Play profile |
|---|---|---|---|---|
| Ubuntu 24.04 | 18.1.3 | 60.31 | 3.12 | not readable (built without it) |
| Ubuntu 26.04 | 21.1.8 | 62.11 | 3.14 | not readable (built without it) |
| Nobara 44, Fedora 44 | 22.1.8 | 62.28 | 3.14 | not readable (built without it) |
| Arch | 23.1.5 | 63.24 | 3.14 | readable |
| macOS 27.2 | 23.1.6 (Homebrew LLVM) | FFmpeg 9.1 | 3.13 | readable |

### Known gaps

- **LLVM 23 play profile:** Clang 22 and older cannot read the upstream LLVM 23 PGO profile; builds succeed without it at slightly lower CPU efficiency. Clang 23+ (e.g. Arch) reads it natively.
- **AMD FSR on Linux:** Requires a Linux `libamd_fidelityfx_vk.so` in the game folder (or `RX_VK_FSR_LIB=<path>`). `setup.sh` does not download one; the built-in upscaler and NVIDIA DLSS (with NGX SDK) remain available.
- **No GUI launcher:** Upstream's Windows launcher does not run on Linux; use the in-game menu, `relink_env.txt`, and `git pull && ./setup.sh --update`.
- **Game-dependent developer tests:** `test_insn`, `test_leaf`, `test_button_glyphs`, `test_ocarina_tex`, and `test_prompt_tex` run in phase 2 rather than phase 1; `test_dll` and `test_import_windows` are Windows-only.

### Fixed in this fork

- **Intel Mesa ANV cold-prep OOM/stall (`gpu/vk/vk_draw.cpp`):** Skip eager 64-variant compute warming (`warm_cs`) by default on `VK_DRIVER_ID_INTEL_OPEN_SOURCE_MESA` (`RX_VK_WARM_COMPUTE=1` to force), preventing 15–46 min stalls and OOM kills during cold prep on Skylake ANV.
- **Linux memory status (`host/posix/win32_posix.c`):** Implemented `GlobalMemoryStatusEx` from `/proc/meminfo` (fixing 0.7.9.4 Linux builds).
- **Linux hotkeys, input, and display (`host/rx_backend.c`, `host/posix/display_sdl.c`, `host/hos_sdl.c`, `gpu/vk/vk_menu.cpp`, `host/nn_applet.c`):** Wired POSIX `take_key_press` (F12 screenshots and menu key latching), custom fullscreen hotkey (`HOS_OPT_KEY_FULLSCREEN`), Scroll Lock, Mouse 4/5, item-wheel mouse controls, SDL video driver logging, and `GetSystemMetrics(SM_CYSCREEN)` for Auto output resolution.
- **Vulkan `/dev/udmabuf` fallback & prep cancellation (`gpu/vk/vk_memory.cpp`, `gpu/vk/vk_draw.cpp`):** Probe allowed udmabuf memory types and cleanly fall back once to `VK_EXT_external_memory_host` on NVIDIA while keeping zero-copy dma-bufs on RADV/ANV; poll `prepare_stopped()` inside compute warming, stage-library builds, and `state_list_prepare` for sub-second exit on window close.
- **Linux memory & filesystem (`host/mouse_native.c`, `host/nn_fs.c`):** Use `mincore()` in `pages_in_use()` to avoid faulting untouched sparse `memfd` pages; split on both `/` and `\` in `make_dirs()`.
- **HDR10 F12 screenshots & Linux DLSS FG log (`gpu/vk/vk_replay.cpp`, `gpu/vk/vk_dlss.cpp`):** Use `vkCmdCopyImage` for `s.hdr && must_sample` 1:1 PQ captures (fixing 1-in-3 rainbow-corrupted HDR screenshots); log `libnvidia-ngx-dlssg.so` on Linux.
- **Linux self-test updates (`nx2/test_vk_linux_presentation.py`, `nx2/test_pgo_rt_linux.py`):** Updated for upstream 0.7.9.3+ FSR loader and Linux link layout.

### Reporting a result

Open an issue on [this fork](https://github.com/L0G1S/ReLink-LinuxMac/issues) with the phase, distro/version, GPU/driver, and relevant log:

- Phases 0–1: `.relink/selftest/selftest-report.txt`
- Phase 2: `~/Games/ReLink/relink_build.log`
- Phases 3–5: `~/Games/ReLink/relink_log.txt` (from a terminal, capture with `~/Games/ReLink/relink > ~/Games/ReLink/relink_log.txt 2>&1`)

## macOS

In progress on the `macos` branch for Apple Silicon. Phases 0–2 pass (full arm64 build via `setup.sh`), while phase 3 currently fails on an 8 GB Mac under KosmicKrisp (Metal shader compiler OOM / slow prep). Full status and next steps: [docs/macos-port.md](docs/macos-port.md).

## Developer reference

Fork-specific Linux components live in `setup.sh`, `scripts/linux/`, and `host/posix/` (which implements the Win32/POSIX shim layer used by `host/` and `gpu/vk/`).

- **Game-free self-test:** `./setup.sh --selftest --skip-deps`
- **Standalone Vulkan backend (`relink_vk.so`):**
  ```bash
  RX_VK_ONLY=1 RX_RELEASE=1 RX_CPM="$PWD/.relink/cpm" OOT_WORK=/tmp/relink-vk \
    .relink/venv/bin/python -I nx2/build.py --standalone --jobs "$(nproc)"
  ```
- **Direct build via `nx2/make_game.py`:**
  ```bash
  export RX_CPM="$PWD/.relink/cpm"
  .relink/venv/bin/python -I nx2/make_game.py --game ~/Downloads/your-game.nup --out ~/Games/ReLink --language en-US
  ```

For the full compilation architecture and upstream build flags, see [docs/upstream-readme.md](docs/upstream-readme.md).

---

## License

Project ReLink is free software under the [GNU General Public License, version 3 or later](LICENSE) (GPL-3.0-or-later).

ReLink-LinuxMac (formerly ProjectReLink-Linux) is a modified version of [Project ReLink](https://github.com/pixl27/ProjectReLink) by pixl27, under the same license. Its Linux and macOS changes were made in November–December 2026.

Project ReLink is a modified version of [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot), a fork of [Hookshot](https://github.com/NotRexed/Hookshot) by NotRexed, both under GPL-3.0-or-later:

    Hookshot: Copyright (C) 2026 NotRexed and the Hookshot contributors
    Longshot: Copyright (C) 2026 the Longshot contributors

Third-party GPL and GPL-compatible components (Eden, suyu, TOTKPort's renderer, Sirit, Vulkan Memory Allocator, SDL, Opus, stb, zbic, a64-kit, AMD FidelityFX) retain their original notices in [NOTICE.md](NOTICE.md).

Project ReLink is an unofficial fan project, not affiliated with or endorsed by Nintendo. The Legend of Zelda and Ocarina of Time are trademarks of Nintendo.
