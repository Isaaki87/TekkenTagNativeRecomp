# Provenance

## What this repository contains
- **Project code** (GPL-3.0-or-later):
  - runtime and host changes;
  - the VU0 G2b genealogy;
  - VU1 composition (`componer_p61.py`);
  - EE recipes (E2, Hor+);
  - build pipeline, launcher, documentation.
- **Third-party code** with its original notices: ps2-web-recomp (MIT, upstream snapshot e026b97 and project root a6189b9), the PCSX2
  microVU donor kernel (GPL-3.0-or-later, PCSX2 1ccd6a8), the Play! VLC tables (BSD-2-Clause). See THIRD_PARTY_NOTICES.md.
- **Metadata about the game**: SHA-256 values of the supported ISO and of regenerated outputs, guest addresses used as recipe anchors,
  scripted input routes. These are facts used to verify identity; they contain no game code.

## What it never contains
ISO, ELF, BIOS, textures, music, video, models, extracted microprograms, translated EE/VU code (`unit_*.cpp`, VU tables,
`pipeline_g2b.inc`), PGO profiles, savestates, memory cards, prebuilt engines.

## Published sources of the PCSX2-derived VU0 component
The VU0 path uses an exact multiplication helper adapted from PCSX2 microVU (upstream revision
`1ccd6a8dc3574771c138849039d71951a3a1c175`, GPL-3.0-or-later), not the complete microVU JIT.
The helper, the fast-kernel wrapper with its exact recovery path, and the adaptation/generation scripts were already published
with v0.1.0, both in this repository and in the official source ZIP. The links below pin repository content to the audited
v0.1.0 revision `08a5725340c7ad531af6fef32227b2332140a0f1`; the ZIP link identifies the official release asset.

- [simd_mul_donor.inc](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/infra/simd_mul_donor.inc).
- [fast_kernels.inc](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/infra/fast_kernels.inc).
- [p20_prepare.py](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/originales/p20_prepare.py).
- [genealogia_g2b.py](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/genealogia_g2b.py).
- [Complete genealogy directory](https://github.com/Isaaki87/TekkenTagNativeRecomp/tree/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia).
- [Official v0.1.0 source ZIP](https://github.com/Isaaki87/TekkenTagNativeRecomp/releases/download/v0.1.0/TekkenTagNativeRecomp-v0.1.0-source.zip).

These links locate the adapted helper and its integration sources; they do **not** establish that the repository or source ZIP
is the complete Corresponding Source of the prebuilt engine. In particular, game-derived generated units are not published here,
and the differences and unresolved licensing questions described in the sections below remain.
This clarification makes no claim of complete GPL compliance for the distributed engine.

## Relation to the released v0.1.0 engine
- The released `TekkenTagNativeRecompEngine.exe` (SHA-256 `b7498b77bcf103af8944583fc9f44cb708c464609ca4ce279d41c5b33b9247e4`) was linked
  from objects built during internal development.
- Its full genealogy was reconstructed: all 89 linked objects and library members were recompiled from their recorded recipes and sources,
  and relinking reproduced the **identical SHA-256**.
- That exact reconstruction depends on internal historical paths, on the historical E2 header (which embeds guest instruction words) and on
  a historical PGO profile, so it is not reproducible from this public tree.
- A build from this repository regenerates the same components from your ISO:
  - EE translation plus E2/Hor+ recipes;
  - captured VU0/VU1 microprograms;
  - G2b;
  - Doble Filo routes;
  - the same runtime, host and GPU code;
  - a fresh local PGO profile.
- Functional equivalence was verified: an experimental clean build from this tree produced the identical full simulation state, the same
  cycle counts and identical frame images as the released engine. This held with and without PGO, in Brazil, Snow, Ogre's Temple, Fire, a
  reference fight and boot→character select, with scripted input. These are finite windows, not a certification of the whole game.
- A source build is **not byte-identical** to the released engine.
- The E2 header here verifies the guest loop by SHA-256 instead of embedding the guest words; semantics are identical barring hash collision.
- Known structural differences from the released engine:
  - VU1 A0FC (Unknown's final stage) is native in the release but interpreted in source builds, because no public capture route reaches that stage;
  - test-only host options (`--press2`, `TTNR_PGO_FLUSH`), inactive in normal play;
  - a fresh local PGO profile;
  - line endings of generated sources (LF vs CRLF; contents are identical).

## Official engine (A) vs a locally built engine (X): verified facts
| | A — released `TekkenTagNativeRecompEngine.exe` | X — built from this repository |
|---|---|---|
| Identity | SHA-256 `b7498b77…47e4`; rebuilt internally byte-identical (89/89 objects identical except the COFF timestamp; identical relink) | different binary (no byte identity) |
| VU1 native programs | 20 + 6 (includes A0FC, Unknown's final stage) | 20 + 5 (A0FC runs on the exact interpreter; impact not measured) |
| PGO | historical profile | fresh local profile (`--pgo`) |
| Functional equivalence | — | 18/18 runs identical to A (full state, cycles, images): Brazil, Snow, Ogre's Temple, Fire, reference fight, boot→select |
| Performance vs A | — | 48/48 windows (4 and 8 physical cores) without state divergence; process CPU −2.6 % … +4.7 %, P95/P99 within thresholds, same cadence |
| Clean build time | — | ≈ 518 s on the development PC |

These are results from finite test windows on one PC, not universal guarantees.

## Open legal and licensing questions (not resolved)
**The source package (`TekkenTagNativeRecomp-v0.1.0-source.zip`) and this repository have not been established as the complete
Corresponding Source of the prebuilt engine A.** Exact reconstruction of A needs internal historical material, including game-derived code.
1. Translated game code is a transformation of the original program. Distributing it requires the rightholder's authorization, which the
   project does not have; there is no documented authorization from Bandai Namco. This repository therefore ships only tools that let each
   user generate that code locally from a copy they own. Whether this fully fits the lawful-user and interoperability exceptions (Directive
   2009/24/EC arts. 5–6; Spanish LPI art. 100) needs professional advice.
2. The engine combines GPL-3.0-or-later code with game-derived code. Conveying a prebuilt engine obliges offering its complete
   Corresponding Source (GPLv3 §6), which would include game-derived code that cannot be licensed under the GPL. This is a structural
   conflict for binary distribution; possible paths are documented in ROADMAP.md (license work) and require decisions outside this repository.
3. Redistribution of the Microsoft VC++ runtime depends on the distributor's Visual Studio license.
4. The notices of the 140 Rust crates compiled into wgpu_native.dll still have to be inventoried for binary releases.
