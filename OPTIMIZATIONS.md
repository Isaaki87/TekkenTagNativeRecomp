# Optimizations in v0.1.0

Each optimization below is **compiled into the released engine**. This was verified by recompiling every object of that engine from its
recorded recipe and relinking it to the identical SHA-256 (see PROVENANCE.md). Benefits are the figures measured historically during
development, on a Ryzen 7 5700X3D unless stated otherwise. They were not re-measured for this document. All optimizations must keep
simulation state identical; regressions are checked with full-state comparisons.

| Name | Problem | Solution | Component | Build switch | Regression tests |
|---|---|---|---|---|---|
| **E2** | The game spins in a frame-wait loop (`unit_0016`, guest PC 0x398CF8) and burns EE time | exact fast-forward of n loop iterations: LCG `x→5x+1` advanced by affine composition; budget 12 per iteration; same exit/pre-emption points. Activates only when the guest code matches by SHA-256 | EE | `PS2_EE_E2_FASTFORWARD=1` + recipe | state identity A/B2/C2 over continuations; disabled (=0) gives identical state |
| **E-DIV** | costly exact FPU division paths | exact division helpers in `fpu.hpp`/`generated.hpp` overlays | EE | header overlay | state identity |
| **UMAC** | slow macro-VU (COP2) helper paths in EE units | fast exact macro-VU header (`vu.hpp`) | EE↔VU0 | header | state identity |
| **G2b** | VU0 microprograms dominated CPU time | 14-stage genealogy generating native VU0 code (`pipeline_g2b.inc`), AVX2/FMA kernels, `P40_REVERSE4_SHUFFLE`, `P40_DEAD_MAC`, exact sticky flags | VU0 | `PS2_VU0_AVX2` | bench + in-game state identity. Historical: combined with C1a, CPU −5…−8 % vs the previous reference |
| **PGO** | branch layout of the VU0 kernel | profile-guided optimization of `vu_micro.cpp` only. Released engine: historical profile; source builds: fresh local profile (`--pgo`) | VU0 | `-fprofile-use` | equivalence A/C; cadence unchanged |
| **VU1 native (Doble Filo)** | VU1 interpreter cost in stages (snow, Brazil, Unknown) | ahead-of-time native routes for captured programs: released engine 20 base + 6 P61 (including A0FC, Unknown's final stage); source builds 20 + 5, because the public capture routes do not reach Unknown's stage, so A0FC uses the exact interpreter there | VU1 | generated tables | Doble Filo A1: snow stage holds 60 FPS; state identity |
| **F74** | GS queue stalls and lost wake-ups | Windows wake-up, 20 µs VU spin, SPSC full-wait fix | sync | `PS2_WIN_QUEUE_WAKEUP=1`, `P45_VU_SPIN_US=20`, `P47_SPSC_FULLWAIT_FIX=1` | stable reference since F74 |
| **P59/P60 pacer** | audio-driven pacing jitter | interpolated pacer: least-squares rate, rate-fix, recovery | host | `P59_PACER=1`, `PS2_PACER_MODE=interpolated` | cadence 60 FPS; audio continuity |
| **Crisol v7** | savestate/interrupt correctness (`g_intc_latched`) | PS2STATE v7, latched-interrupt fix | system/IOP libs | overlays | savestate round-trip, state identity |
| **G4-O1b CLUT / batched decode** | redundant CLUT uploads and texture decodes | CLUT reuse (32 ways) and batched decode | GPU | `PS2_GPU_CLUT_O1A/O1B`, `PS2_GPU_DECODE_BATCH`, `PS2_GPU_CLUT_O1B_WAYS=32` (runtime) | multithread image identity in 6 scenes. Historical GPU −35…−54 % (CLUT) |
| **C1 (GS)** | per-draw overhead on constant-alpha draws | constant-alpha WGSL path and GS min/max fix | GS/GPU | `PS2_GS_CONSTANT_ALPHA=1` | image identity |
| **Hor+** (experimental) | 4:3 only | projection, HUD and VS-face hooks for 16:9 | EE recipe + host | `--horplus` | 4:3 state identical with Hor+ off. FMV stretched (open) |

**Not included:** D1cb and other discarded experiments.

**Known gap in source builds:** VU1 program A0FC (Unknown's final stage) is native in the released engine. A source build cannot capture it
yet, because no scripted route reaches that stage, so it runs on the exact interpreter. Same results, higher CPU cost in that stage. A
capture route for that stage is the missing piece.

Source builds also contain two **test-only** host additions that are inactive in normal play: `--press2` (scripted input for port 2) and
`TTNR_PGO_FLUSH` (training builds only).
