# Phase49: insert the basic AOT translation of VU0 image 485CC1C0F513796D (verbatim output of the phase4 generator
# work/build-phase4/vurecomp.exe, sha ea5593d6..., from the phase48 recording) into the base's pipeline.inc of
# work/tekken-phase40-vu0diag @ 67e7ea8 (branch diagnostic/phase49-aot). Deterministic; writes CRLF like the original.
#  - copied block: from "static const std::uint8_t vu0_code_485CC1C0F513796D" through its dispatcher function, unchanged
#    (scalar commit(r,out): no packed publication, no R4, no Dead MAC; literal watchdog 1000000u as generated)
#  - inserted just before the image table; the table gets the new row AFTER the existing 7A849CC518A9087B row (index 0 kept)
#  - g_vu0_image_count 1 -> 2. Nothing else in the file changes (asserted).
from pathlib import Path
R = Path(r'@TTNR_SANDBOX@'); T = R / 'work/tekken-phase40-vu0diag'; F = T / 'diagnostic/phase40-vu0/pipeline.inc'
gen = (R / 'outputs/phase49/gen/vu0_485CC_exact.inc').read_text().replace('\r\n', '\n')
a = gen.index('static const std::uint8_t vu0_code_485CC1C0F513796D'); b = gen.index('static const Vu0NativeImage g_vu0_images[]={'); block = gen[a:b]
assert block.count('static VU0_NATIVE_TARGET Vu0Metrics vu0_native_485CC1C0F513796D_') == 3 and block.endswith('default:std::abort();}}\n')
src = F.read_bytes().decode(); assert '\r\n' in src; s = src.replace('\r\n', '\n')
anchor = 'static const Vu0NativeImage g_vu0_images[]={\n{vu0_code_7A849CC518A9087B,vu0_native_7A849CC518A9087B,vu0_entries_7A849CC518A9087B,4},\n'
assert s.count(anchor) == 1 and s.count('static constexpr unsigned g_vu0_image_count=1;') == 1 and '485CC1C0F513796D' not in s
new = s.replace(anchor, block + anchor + '{vu0_code_485CC1C0F513796D,vu0_native_485CC1C0F513796D,vu0_entries_485CC1C0F513796D,3},\n').replace('static constexpr unsigned g_vu0_image_count=1;', 'static constexpr unsigned g_vu0_image_count=2;')
assert new.replace(block, '', 1).replace('{vu0_code_485CC1C0F513796D,vu0_native_485CC1C0F513796D,vu0_entries_485CC1C0F513796D,3},\n', '').replace('g_vu0_image_count=2;', 'g_vu0_image_count=1;') == s
F.write_bytes(new.replace('\n', '\r\n').encode()); print('inserted', len(block), 'bytes; lines', new.count('\n'))
