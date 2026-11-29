# Architecture

```
                    your ISO (SLUS-20001 v2.00)
                              │  engine/pipeline.py (local, never distributed)
   ┌──────────────────────────┼─────────────────────────────────────────────┐
   │ eerecomp  → EE unit_*.cpp → recetas_ee (E2, Hor+)                       │
   │ capture runs → VU microprograms → vurecomp (VU1 20+5) / G2b (VU0)       │
   └──────────────────────────┬─────────────────────────────────────────────┘
                              ▼  clang 23.1.4 (+ optional local PGO)
 ┌───────────────────────────────────────────────────────────────────────────┐
 │ TekkenTagNativeRecompEngine.exe                                            │
 │  EE (translated MIPS R5900)  ──calls──►  runtime: memory, kernel/syscalls  │
 │   │ COP2 macro ops ─► VU0 (G2b native + exact fallback)                    │
 │   │ DMA ─► DMAC ─► VIF1 ─► VU1 (native routes / interpreter) ─► GIF        │
 │   │                                         GS queue (SPSC, F74) ─► GS     │
 │   │ IPU (MPEG-2 video)   IOP HLE: SIF, CDVD, SPU2 audio, SIO2 pads/card    │
 │   ▼                                                                        │
 │  GS ─► WebGPU renderer (wgpu-native: Vulkan / D3D12), CLUT/decode caches   │
 │  host: SDL2 window, input, audio, interpolated pacer (60 FPS cap)          │
 └───────────────────────────────────────────────────────────────────────────┘
        ▲ started by TekkenTagNativeRecomp.exe (launcher: ISO check, options)
```

| Component | Sources | Notes |
|---|---|---|
| EE | generated `unit_*.cpp` (local), `fuentes/motor/runtime/include/ps2/{cpu,fpu,mmi,generated}.hpp` | static translation of each guest function. `generated.hpp`/`fpu.hpp` carry E-DIV exact division; `vu.hpp` carries the UMAC fast macro-VU paths |
| VU0 | `runtime/src/vu_micro.cpp` + `pipeline_g2b.inc` (local) | microprograms compiled ahead of time through the G2b genealogy (`herramientas/genealogia`); AVX2/FMA kernels; exact flag publication |
| VU1 | generated VU1 tables (local) + Doble Filo routes | native routes for captured programs; the exact interpreter (`vu_jit*`) for the rest (in source builds, this includes A0FC) |
| GS / GPU | `runtime/src/gs/*`, `gs/gpu/gpu.cpp`, `shaders/*` | GIF/GS emulation; WebGPU renderer with CLUT reuse (G4-O1b), batched decode, constant-alpha path (C1); software rasterizer for reference |
| Queue / sync | `runtime/src/gs/queue.cpp` | single-producer/single-consumer GS queue; Windows wake-up, 20 µs VU spin, full-wait fix (F74) |
| IOP | `runtime/src/iop/*` | high-level emulation of the IOP modules the game uses (SIF, CDVD, SPU2, SIO2, pads, memory card) |
| IPU | `runtime/src/ipu/*` | MPEG-2 decoding for FMV |
| System/state | `runtime/src/system.cpp`, `state.hpp` | frame loop, interrupts, PS2STATE v7 savestates (Crisol) |
| Host | `fuentes/motor/host/{main,window}.cpp` | SDL2 window, input (2 ports), audio device, P59 interpolated pacer, Hor+ presentation |
| Launcher | `launcher/src/*.cs` | ISO identity, ELF extraction, options (Display/Controls), memory-card creation only if missing |

**Frame pacing:** the game's own frame loop runs at 60 Hz. The host pacer (P59/P60, `PS2_PACER_MODE=interpolated`) synchronizes
presentation with the audio clock. The cap is part of the simulation contract and is not a tuning knob.

**Data flow per frame:** EE game logic → VU0 macro math → DMA lists to VIF1 → VU1 transforms → GIF packets → GS queue → GPU draw/present.
