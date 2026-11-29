# Contributing

Thank you for helping. TTNR values **fidelity over speed**: a change that alters game behaviour is a bug, even if it is faster.

## Ground rules
1. **Never commit game-derived material**: ISO, ELF, BIOS, generated `unit_*.cpp`, VU tables, `pipeline_g2b.inc`, captures, profiles
   (`*.profdata`, `*.profraw`), savestates, memory cards, screenshots of copyrighted content beyond what an issue strictly needs.
   `.gitignore` covers the usual paths; review your diff anyway.
2. **Fidelity:** keep simulation state identical. Compare full savestates and cycle counts before and after your change with identical
   inputs (`--run`, `--press`, `--load-state`, `--save-state`).
3. **60 FPS cap and pacing are fixed.** Do not unlock or change them.
4. **Efficiency:** report CPU process time per frame, median and P95/P99 frame time, frames over 16.67 ms, on 4 and 8 cores, Vulkan x1,
   4:3, with identical scenes. Investigate any CPU cost increase > 5 % or P95/P99 increase > 10 %.
5. **Portability:** no machine-specific flags (`-march=native`, …). Do not raise the ISA requirement above x86-64 + AVX2 + FMA3 without
   discussion.
6. **Licensing:** add an SPDX header to new files. Third-party code needs a compatible license and an entry in THIRD_PARTY_NOTICES.md.
   Contributions are accepted under GPL-3.0-or-later.
7. **Reproducibility:** pin tool versions; no network access during builds; no hidden environment variables.

## Workflow
- Set up the toolchain from BUILDING.md and run `pipeline.py prepare` once.
- Open an issue first for large changes (architecture, renderer, timing).
- One topic per pull request. Describe: problem, solution, evidence (state identity + measurements), risks.
- Bug reports: use the template; include your launcher logs (`datos\Logs`, `datos\GameLogs`), hardware, driver, settings. Remove any
  personal paths.
