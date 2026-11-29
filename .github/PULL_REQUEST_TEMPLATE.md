## What and why

## Evidence
- [ ] Full-state identity before/after (scenes, frames, inputs)
- [ ] Measurements: CPU per frame, median/P95/P99, frames > 16.67 ms (4 and 8 cores, Vulkan x1, 4:3)
- [ ] 60 FPS cap and pacing unchanged

## Hygiene
- [ ] No ISO/ELF/generated code/profiles/savestates/cards in the diff
- [ ] SPDX headers on new files; THIRD_PARTY_NOTICES updated if needed
- [ ] No machine-specific compiler flags
