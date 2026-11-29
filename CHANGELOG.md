# Changelog

## v0.1.0 — first public release (Windows x64)
- Native engine for Tekken Tag Tournament NTSC-U v2.00 (SLUS-20001). The EE is statically translated; VU0 runs through native G2b code
  with PGO; VU1 uses native routes (20+6 in the released engine, 20+5 in source builds) with an exact interpreter fallback; the renderer is
  WebGPU (Vulkan, Direct3D 12 experimental).
- Optimizations: E2, E-DIV, UMAC, G2b, F74 queue fixes, P59/P60 interpolated pacer, Crisol v7, G4-O1b CLUT/decode, C1 constant alpha
  (see OPTIMIZATIONS.md).
- Launcher: ISO identity check, ES/EN, Display/Controls options, memory card created only if missing (game-managed saves), no automatic
  backups, no updater, no telemetry.
- Experimental: Direct3D 12, 16:9 Hor+ (FMV stretched).
- Known limitations: Windows only; AVX2+FMA3 required; source builds run A0FC on the interpreter; ROG Ally X not certified.
- Erratum: the v0.1.0 package README states that Unknown's stage uses the interpreted path. The released engine actually runs A0FC natively.
