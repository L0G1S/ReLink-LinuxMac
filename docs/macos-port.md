# The macOS port: where it stands

Written 2026-11-29, when testing moved from an 8 GB MacBook to a bigger Mac. The code is on the `macos` branch (tip
`a98523e`). The first Mac reached a full build, but no picture from the game.

How to read it: **[M]** measured on the MacBook, as its Claude session reported it (nobody else has the machine).
**[C]** checked in this repository's source, or run on the Nobara laptop. **[I]** inferred, not tested.

## The test machine

MacBook `Mac17,5`: Apple A18 Pro (2 performance and 4 efficiency cores), 8 GB, 16 KB pages, macOS 27.2.1, Xcode SDK 27.2. Homebrew LLVM 23.1.6, FFmpeg
9.1, SDL 3.4.20, sdl2-compat 2.32.74, Python 3.13.18, bash 5.3.20. LunarG Vulkan SDK 1.4.363 in `/usr/local`, with
MoltenVK 1.4.2 and Mesa's KosmicKrisp. **[M]**

## What works

| | Result | |
|---|---|---|
| Vulkan back end | `relink_vk.dylib` builds and links | [M] |
| Host layer | 44 sources link; only the game's own 25 symbols are missing | [M] |
| Game-free tests | 25 passed, 0 skipped (at `8088545`) | [M] |
| Full build | 34 min 28 s with `make_game.py` and the play profile, 0 failures; largest compiler 2.71 GB, swap peak 5.0 GB | [M] |
| Rebuild through `setup.sh --update` | 24 min 13 s, 0 failures | [M] |
| `setup.sh` from a `.nup` into a new folder | **never run** | |
| Vulkan probe | window, swapchain and host memory import pass on KosmicKrisp and MoltenVK; on Nobara too (with the window at `521947e`, without it at `a98523e`) | [M] [C] |
| Linux unaffected | at `a98523e`: the Nobara self-test passes and the object keys are unchanged. Ubuntu, Fedora and Arch containers only up to `72067e6` | [C] |

## The three starts

| | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| Settings | defaults | `RX_VK_PRECOMPILE=0 RX_VK_LEAN_PIPELINES=1` | run 2's, and `HOS_VCORE_ESCAPE_US=20000 HOS_VCORE_ESCAPE_EQ_US=20000` |
| Ended | stopped by hand, 6.5 min | the game aborted itself at 95 s (`rmbl::VibrationThread`, `nn::diag::AbortImpl`) | stopped by hand, about 5 min |
| Reached | shader preparation, 895 of 38,809 | audio opened; no save mount, no presents | first in-play compute pipelines; **no audio**, no presents |
| Seen by the user | black window | nobody was watching | black, silent |
| "ran without a core" lines | not reported | 40 | 0 |
| Metal compiler | about 400 % CPU | idle when looked at (about 80 s) | 15 crashes, 4 pipelines failed |

Run 1 is the `72067e6` build (compiler threads at low priority); runs 2 and 3 are `e61b833` (that fixed). So run 1 differs from the others in
two ways, the settings and the build.

**Run 3 did not get past run 2.** It stopped before audio, where run 2's starvation began. All columns: **[M]**.

Set both `RX_VK_` variables together: `RX_VK_PRECOMPILE` at any value turns lean pipelines off unless
`RX_VK_LEAN_PIPELINES` is set too (`pipelines_lean()` in `gpu/vk/vk_draw.cpp`) **[C]**.

## Blockers

### 1. Apple's Metal compiler runs out of memory

`MTLCompilerService` aborts about every 15 s, in LLVM's SROA / PromoteMemToReg, on an exception thrown from `operator new`, while KosmicKrisp compiles
a pipeline from generated Metal source **[M]**. The crash reports list 7.3 GB of `Malloc` regions: that is a virtual total, not a measured resident peak.

**Probably not the mesh-shader fallback**, which earlier reports blamed: run 3's log has 0 "fallback: compiling stage" lines and 46 "in play: compute"
lines, and the failures come among those **[M]**. Which programs they are is unknown. That a Mac with more memory gets through, and that this also explains
run 1's pace, are **[I]**.

### 2. The translator is told the GPU has features it lacks

Neither Mac driver reports `shaderFloat64` or 64-bit atomics **[M]**. `gpu/vk/vk_shader.cpp` sets `support_float64`,
`support_int64` and `support_int64_atomics` to true without asking the device. `LowerFp64ToFp32` runs only when
`support_float64` is false, so it never runs on the Mac, and 64-bit atomics are emitted as they are **[C]**. The float controls (denormals)
and others in `make_profile()` are fixed the same way. Such shaders are invalid on this device. Whether the game uses them, and
whether they are the ones that fail, is **[I]**. It costs little to test. `vk_shader.cpp` is part of the shader stamp, so changing it discards the translated programs already cached.

### 3. Shader preparation is slow

44 programs in about 6 minutes after a quick first 851 **[M]**. "35 hours" extends the best stretch of one run (18 a minute); the worst (5 a minute) gives 130. Treat it as "far too long", not as a
forecast. Samples showed the workers in pipeline creation, in `newLibraryWithSource` **[M]**. "A minute per pipeline", and Metal's disk cache making later starts cheap, are **[I]**. Do not
compare with Nobara's 50.6 s: that start left out the driver's part of the preparation.

### 4. Threads starve at start-up

In run 2 the main thread spun in `f_8080b4c0`, a bounded queue's pop, waiting for a slot to be published **[M]**. Why its producer does not run
(a priority inversion, the 2+4 core split) is **[I]**, and so is the abort being a consequence. Run 3's shorter escape is **not** evidence of a fix, since
it stopped earlier. Linux: 0 such lines, and 0 escapes in all 33 summaries of the play log **[C]**. The comment in `host/hos_thread.c` gives escape defaults of 1000 and
20000 us; the code has 2000000 for both **[C]**.

### 5. The window is black

The probe showed, and the user saw, pictures copied from host memory to the swapchain **[M]**. The probe repeats the renderer's steps in its own code, so
this clears KosmicKrisp's copy and present, not the renderer's. Not yet looked at: the start-up bitmap's pixels, and `present_image`'s order.

## Ruled out

- **LDAR/STLR memory ordering.** a64-kit emits them as plain accesses, but `nx2/insn.py` takes them first and emits sequentially consistent atomics; LDAPR is an
  acquire load **[C]**. Other ARM ordering problems are not excluded.
- **16 KB pages against the game's own protections.** `SetMemoryPermission` and `SetMemoryAttribute` return OK and apply nothing, on every platform **[C]**. The rest of that analysis is the Mac session's **[M]**. Two debugging
  watches do need 4 KB pages, and say so (`791db2e`).
- **`VK_KHR_portability_subset` for KosmicKrisp.** Not needed; MoltenVK stays hidden until the renderer opts in **[M]**.

## On the next Mac, in this order

1. `git clone -b macos`, then `./setup.sh --nup <file>` into a new folder. This is also the first test of that path. Record the memory and the chip.
2. `./setup.sh --selftest`, then `.relink/venv/bin/python -I scripts/linux/vk_probe.py`.
3. Run with default settings first, and let the preparation go for an hour, to have a baseline. Start it as `relink 2> relink_log.txt`: from a terminal, the log goes to the terminal.
4. Blocker 2: take the `support_*` values from the device and compare. They belong in the shader cache's stamp.
5. Log each pipeline's time, kind, key and size; save the SPIR-V of those that fail or pass 10 s; compile those alone on KosmicKrisp and on MoltenVK.
   The logging half is written but never built or run: on the MacBook, `.relink/logs/step5-pipe-log-uncommitted.patch` (183 lines, `vk_draw.cpp` and
   `vk_main.cpp`; `RX_VK_PIPE_LOG=1`, `RX_VK_PIPE_DUMP=<dir>`). It wraps `vkCreateShaderModule` to keep each module's SPIR-V and times every compute and graphics attempt.
6. Starvation: change one setting at a time, and compare runs only if they reach the same log line.
7. The black window, with a captured frame.

## Files and state

- `macos` changes these files that upstream owns, so an upstream merge can conflict there: `nx2/build.py`, `nx2/make_game.py`, `nx2/test_mem_gate.py`, `host/hos_main.c`,
  `hos_setjmp.c`, `hos_thread.c`, `mkw_glue.c`, `nvn_native.c`, `pgo_rt.c`, and `gpu/vk/vk_internal.h`, `vk_main.cpp`, `vk_memory.cpp`, `vk_replay.cpp`; also `host/posix/`
  and the README, which `linux-setup` changes too.
- Still only on the MacBook, in `~/ProjectReLink-Linux/.relink/logs/`: the step 5 patch, the logs of the three runs, two thread samples and the 15 crash
  reports. Copy them off before it is wiped. The `.nup` is in that clone's folder (git ignores it); the game folder is 26 GB. `macos` lacks `linux-setup`'s later commits, this page included.
- Mac-session design proposal for later: a high-priority thread that keeps polling without progress hands its core to the longest waiter. Not written.
