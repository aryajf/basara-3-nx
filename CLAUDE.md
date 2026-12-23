# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project state

Static recompilation port of the Wii game *Sengoku Basara 3 Utage* (`S3HJ08`, NTSC-J, rev 0) to Nintendo Switch (`.nro`), built on the nx-mod toolkit (libdol-nx + libwii-nx, native GX renderer on deko3d). This repo holds only scripts, the game project's configuration, patches and docs; the toolkit, the translated C++ and every build output live outside it (see below). Phases 0-2 are done (run 12: menus and gameplay appear and play); performance (phase 5) is in progress: 60 fps is the goal everywhere the game itself asks for it. `docs/STATUS.md` has the per-build and per-run findings, `docs/FACTS.md` the disc/executable facts, `PLAN.md` (Indonesian) the phase checklists. Keep all three updated after every build and every testing run.

The sister project `C:\Users\Administrator\Downloads\basara-2-nx` (github.com/aryajf/basara-2-nx, PRIVATE) is the stable reference port: *Sengoku Basara 2 Heroes* on the same toolkit, running at 55-60 fps after 48 testing runs. Its `CLAUDE.md`, `docs/STATUS.md` and `switch/basara2-nx/native/` are the first place to look when a problem appears here (boot hangs, frame pacing, port menu, performance work). But Basara 3 Utage uses a different engine (Capcom's **MT Framework**, Mobiclip `.mo` video, DSP ADPCM `.dspw` streams, `.arc` archives, RVL SDK Aug 2010, NW4R G3D) - Basara 2's address-bound natives (gxbreakpt, skinning, movie, mpeg, synth, collision, bootstrap, widescreen) do not apply; re-derive anything game-specific from this DOL.

The user writes in Indonesian; reply in Indonesian. User-facing docs (README, PLAN, STATUS, FACTS) are in Indonesian.

## Layout

- `switch/basara3-nx/`: the game project for nx-mod - `recomp.yml` (entry 0x80004050, SDA bases, `function_map`, `display_name`), `game.toml` (pinned `main.dol` SHA-256), `bindings.json` (scanner + find-globals + manual, merged by the build script; keep it equal to the WSL copy), `bindings.manual.json` (hand-verified bindings; `null` removes a scanner binding), `globals.json`, `functions.extra.map` (function starts the scanner misses, merged into `functions.map` by the build script; add here when a run stops with `missing_target`, then retranslate), `nro.ini` (title/author/version), `native/basara3_game.cpp` (guest OS scheduler layout from `wiinx-scan os-globals`), `native/basara3_boot.cpp` (low memory before guest code: required IOS at 0x80003188, MEM1 arena above the 192 KiB stack; guest console text to `console.log` as `[guest]`), `native/basara3_vi.cpp` (the frame flip at 0x8071B3A4 needs a real retrace wait), `native/basara3_nand.cpp` (NAND folders IOS/ES provide: empty `/tmp`, the title data folder; also turns `debug.nand_trace` on until saving is confirmed), `native/basara3_audio.cpp` (`AIStopDMA` 0x805590F0), `native/basara3_perf.cpp` (answers the toolkit's port-menu hooks, since this game has no menu: graphics options `0x2000` draw thread, `0x100000` settled textures, `0x200000` fast TEV; camera inversion; resolution steps when GPU-bound; a temporary profiler; it never touches the clocks - the user sets them with sys-clk/Horizon-OC), `native/basara3_threadexit.cpp` (a thread whose function returns goes through `OSExitThread`, patch 0009; host test in `tools/tests/thread-return/`), `native/basara3_romcache.cpp` (no background copies of `.arc` files to NAND: `0x807256A0` answers 0), `native/basara3_heapcheck.cpp` (libnx heap diagnostics, `logs/heap.log`, from basara2-nx). This is the tracked copy; `tools/build-basara3.sh` syncs it to the build tree.
- `tools/`: `extract-disc.ps1` (Windows: DolphinTool header/verify/extract; reuses basara-2-nx's Dolphin; refuses only Medium/High verify problems because this dump is a rebuilt image), `build-basara3.sh` (disc -> translate -> `.nro`, `--stage`, `--recomp`, `--skip-translate`, `--rescan`), `setup-wsl.sh` / `build-uam.sh` (environment, copied from basara-2-nx; pins and patches), `listen-log.ps1` (UDP log receiver), `make-icon.ps1` (cover-art.jpg -> `switch/basara3-nx/icon.jpg`), `analysis/` (`mmioscan.py` unbound functions touching unemulated MMIO, `fninfo.py` per-function MMIO/strings/calls, `xref.py`, `threads.py` MEM1 thread dump, `pcprof.py` profiler), `tests/thread-return/run.sh` (WSL: runs the toolkit's real scheduler on the PC, must fail without and pass with `basara3_threadexit.cpp`), `tests/tev-fast/run.sh` (WSL, needs `libegl-dev libgl-dev`: random TEV set-ups drawn by the old and the fast shaders in llvmpipe, and compiled by UAM), `tests/strip-path/run.sh` (WSL: random GX streams, the short way through strips against the long one), `tests/guest-access/run.sh` (WSL, needs `g++-aarch64-linux-gnu qemu-user`: slim guest access against the full form), `tests/pc-run/run.sh` (same packages: maps the built Switch ELF, replaces svc/fs/nv/window/audio/pad functions and runs the game on the PC without a picture; steer it by appending lines to the pad file; finds crashes, hangs, broken saves and leaks, not frame rates).
- `patches/libdol-nx/`: basara-2-nx's toolkit patches 0001-0005, already applied in `~/nx/libdol-nx`, plus `patches/libwii-nx/0001` (NAND API calls in `debug.nand_trace`), 0006 (weak hook for guest console text), 0007 (weak hook `WiinxViMustWait`: no late-frame skip of `VIWaitForRetrace`), 0009 (weak hook `WiinxThreadReturned`: what happens when a guest thread's function returns) and 0010 (fast TEV shaders behind option `0x200000`, settled textures behind `0x100000`, runs of strips read once: `gx_deferred.hpp`) and 0011 (slim guest memory access with register-keeping slow calls in `src/cpu/guest_slow_access.cpp`, the GX pipe window, shorter float/paired/CR code, `WIINX_NO_CALL_HOOK`, `WIINX_SHARD_FLAGS` passed by `wiinx-build`), all from this project. There is no 0008 (a run-10 diagnostic, removed). The toolkit tree is SHARED with basara2-nx: any toolkit change must keep basara2-nx building and working; prefer game-side natives and weak hooks in `switch/basara3-nx/native/`.
- `testing_logs/` (git-ignored): build/scan logs (`build1.log`, `scan-*.txt`, `mmioscan.txt`) and, per hardware run, the Switch's `logs/` folder as `runN/`.
- `output/` (git-ignored): `disc/` (extracted disc), `switch/basara3-nx/` (SD-card staging: NRO, `system/dsp_coef.bin`, `system/bootstrap/shared2`, `disc` = NTFS junction to `output/disc`), `recomp/` (readable copy of the translated C++). Never delete `output/switch` recursively with PowerShell 5.1 without removing the junction first (`cmd /c rmdir output\switch\basara3-nx\disc`).
- `Sengoku Basara 3 Utage.iso`: the disc image (input, read-only, never committed).

Outside the repo, on this PC: WSL2 Ubuntu build tree `~/nx/{libdol-nx,libwii-nx,wii-nx,aurora-wiicompiled}`, UAM at `~/nx/haloce-nx/build/switch/`, this game's build at `~/nx/basara3-nx/` (`disc` symlink to `output/disc`, `functions.map`, `scan.txt`, `generated/`, `build/basara3-nx.nro`, `build/libdol-nx-build/WiiCompiled.elf`). .NET 8 in `~/.dotnet`, devkitPro in `/opt/devkitpro`. The WSL disk (`ext4.vhdx`) and the repo are both on C:, which has little free space (~18 GB at the start); check before large steps.

## This PC (ThinkPad X13 G2)

The paths above that mention `C:\Users\Administrator` and the basara-2-nx checkout belong to the previous PC; basara2-nx is not present here. Here: WSL2 Ubuntu 24.04 lives in `D:\WSL\Ubuntu` (12 GB RAM, 8 threads, user `arya`, `tools/install-wsl.ps1`), build with `--jobs 6` (full build about 105 min, relink about 1.5 min). devkitpro.org answers this connection with 403, so `/opt/devkitpro` was copied from the official `devkitpro/devkita64` Docker Hub image.

## Commands

Run Linux-side commands through `wsl -d Ubuntu --exec bash -c '...'` (plain `wsl -- ...` re-parses `$variables`; Git Bash rewrites `~`/`/home` paths, so do not pass WSL paths through it). apt needs root: `wsl -d Ubuntu -u root --exec ...`.

```sh
# Windows, once: extract the disc
powershell -ExecutionPolicy Bypass -File tools\extract-disc.ps1 -Iso "Sengoku Basara 3 Utage.iso" -Out output
# WSL: full build (translate + compile + stage + readable C++ copy)
tools/build-basara3.sh output/disc --jobs 5 --stage output --recomp output/recomp > testing_logs/buildN.log 2>&1
# WSL: rebuild only (natives/config changed, no retranslate)
tools/build-basara3.sh output/disc --skip-translate --jobs 5 --stage output
# Windows, once after the first stage: the disc junction in the SD staging
cmd /c mklink /J output\switch\basara3-nx\disc output\disc
# analysis
python3 tools/analysis/mmioscan.py ~/nx/basara3-nx/disc/sys/main.dol ~/nx/basara3-nx/functions.map ~/nx/basara3-nx/bindings.json
python3 tools/analysis/fninfo.py ~/nx/basara3-nx/disc/sys/main.dol ~/nx/basara3-nx/functions.map ~/nx/basara3-nx/bindings.json 805BF890
```

The user's other project (`~/kabuto-build`) may share the same WSL RAM; there is no wait rule, but heavy parallel jobs can OOM (`cc1plus` killed), so lower `--jobs` if both run. The translator runs with two threads (`--translate-threads 2`, the default, the user's choice). `wiinx-translate` caps the .NET heap at `HEAP_MB` (default 1536 MB) whenever `--threads` <= 2; this DOL needs more, so `build-basara3.sh` passes `HEAP_MB=5120` (the build-1 OutOfMemoryException was that cap, not WSL RAM or the thread count). Each shard compile needs about 1 GB RAM; WSL has ~7.6 GB, so `--jobs 5` is the ceiling. A new native override needs a retranslate (incremental). Our tests are in `tools/tests/*/run.sh`; the toolkit's checks are `ctest` in a host build of libdol-nx. The hardware run is the user's part: they copy `output\switch` to the SD card, run the NRO through title override (hold R on a game), and return `sdmc:/switch/basara3-nx/logs/` into `testing_logs/runN/`.

## Bring-up rules learned on basara2-nx

- Bind a native in place of a game function only if that function provably touches unemulated hardware (Hollywood `0xCD0000xx`, DSP, DI, AI). Never bind `DVDInit` (its native skips the game's `__DVDFSInit`, so every `DVDOpen` fails).
- The SDK's internal `nand*` helpers look like the public `NAND*` API; binding them breaks saves.
- If the game stops after a few frames with threads waiting on a queue, suspect frame pacing on the GX FIFO breakpoint / draw-sync token (the native renderer processes the FIFO on write, so no CP interrupt and `PE_TOKEN` stays 0): dump MEM1 threads with `threads.py`, find the game's `GXSetBreakPtCallback` and `GXSetDrawSync` callers, and add a game native as basara2-nx did (`basara2_gxbreakpt.cpp`).
- Logs are cut when the game is closed through HOME; a clean exit path (port menu) gives complete logs.
- Write diagnostics first (boot log milestones, dumps) when the cause is not visible from the log.

## Handling the disc image

- The ISO is ~4 GB of binary data. Never read it whole or dump it into context; inspect specific offsets only.
- Treat it as read-only; write extracted or derived files to separate directories.
- The dump is a rebuilt image (no update partition, fakesigned); pin the `main.dol` SHA-256 (`8d1abfe2...f47b`) instead of the image hash.
- Keep the ISO, extracted data, translated C++ (`generated/`, `output/recomp/`) and `.nro` files out of version control (`.gitignore` covers them). They are derived from Capcom's game and must never be distributed; an NRO may only go to a PRIVATE repository's releases.
