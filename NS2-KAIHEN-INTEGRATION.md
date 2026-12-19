# NS2 / kaiHEN real-hardware integration fork

**Upstream**: [fxbiidev/hyrule-cheat-menu](https://github.com/fxbiidev/hyrule-cheat-menu) v1.2.1 (`98322eb`)
**This branch**: `ns2-kaihen-integration` — first real-hardware port, developed against
retail OoT NS2 (`0400486024dec000`) v1.1.1 on JPN Switch 2 / FW 23.0.1 / kaiHEN 20261201.1.

Upstream v1.2.1 was verified only on PC emulators and had never run on a real console.
This branch is the delta that makes it actually work on hardware, plus the diagnostic
facilities used to get there. All menu/cheat design credit goes to the upstream author.

## What works (real hardware, 2026-12)

- Boot chain: cold start → user select → continue game → gameplay, process stable
- R3 menu open/close, NVN overlay capture/composite pipeline (upstream design intact)
- **Native world pause while menu is open** via pause-manager table entry `#16`
  (`0xba597383`, the game's own PLUS backpack hold pause): verified on retail hardware
  with bomb-fuse freeze test; `pad_read` and `present` continue at 60 FPS while gameplay
  simulation is frozen, and closing the menu cleanly releases the pause (`refcount 1 → 0`)
- Deployment either as `/kaihen/contents/<tid>/exefs/subsdk8` or via stock SeedSwap `mods/`

## Known regressions / honest caveats

1. ~~World does not pause while the menu is open~~ — **Resolved**: switched from the
   failed `dt-freeze` experiment to native `GAME_request_pause(0xba597383)` /
   `GAME_release_pause(0xba597383)` with a 1.5 s present-stall safety watchdog.
2. Cheat effect application (God Mode etc.) verified only at hook level (`hook fired`),
   not yet end-to-end in combat. FAST TRAVEL / ITEM MANAGER tabs untested on hardware.
3. Diagnostic ring-buffer logging (`HCMLOG1` in BSS, exported by an external scanner
   to `/kaihen/hcm-memlog.txt`) is compiled in depending on `HCM_DIAG` / `HCM_PM_WATCH` —
   intended to be compiled out or removed for a clean upstreamable build.

## Main technical deltas vs v1.2.1

- svc inline-asm correctness: kernel returns thread handle/priority in **x1**, not memory;
  all svc wrappers now clobber x1–x8 (missing clobbers killed threads nondeterministically)
- `find_main()`: bidirectional memory enumeration; accept execute-only (perm 4) main
  with MOD0 structural validation — NS2 retail main is XO-mapped
- worker thread (50 Hz) polling NVN dispatch slots: at HCM init the slots are still zero,
  the upstream single-shot graphics path can never fire on hardware
- static BSS backing (~30.7 MB) replaces runtime-resolved `nn::os::AllocateMemory`
  (symbol resolution fails in this process); render target is 2560×1440 RGBA8
- `src/sdk_fixed.c`: fixed-offset SDK symbol resolution fallback (pinned profile)
- `src/guest-nodebug.c`: debug-stripped guest variant used in build experiments

## Build

Same pipeline as upstream (`build.py`, zig toolchain). Extra knobs: `HCM_CFLAGS` env
injection, `HCM_DIAG` / `HCM_FS_PROBE` compile-time gates for the diagnostics.

## License / attribution note

Upstream repository carries no license file. This fork is published under GitHub's
fork mechanism for reference and collaboration with the upstream author; all rights
to the original design remain with the upstream author. If the author wants any part
of this integrated, everything here is offered for upstreaming.
