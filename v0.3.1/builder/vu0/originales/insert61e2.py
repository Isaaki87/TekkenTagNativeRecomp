# Phase61E experiment 2 (VU tree work/tekken-phase40-vu0diag, branch experimental/phase61e-vu0 from 3640138 = C50 VU0 source).
# In the three native functions of the character-select VU0 image 485CC1C0F513796D (added in phase49 as the generator's "basic
# variant": scalar commit, no packed publication, no Dead MAC), every publication p50_commit_485(r,out) becomes commit_packed(r,out),
# the SIMD publication the combat image 7A849CC518A9087B already uses (pipeline.inc lines 7-36, always_inline, fuzz-verified in phase40):
#   VF/ACC write = blend of the dest lanes; MAC = Z (exponent 0) | S (sign) << 4 | O (0x7FFFFFFF) << 12 in the same lane order (reverse4);
#   STATUS = the same Z/S/O summary bits and sticky copy, U never set, I/D bits kept: bit-identical to p50_commit_485 -> p50_set_flags_485.
# commit_packed is local to pipeline.inc, so the runtime's commit()/set_flags() call graph (phase50 PGO constraint) is unchanged.
# Nothing else changes: the FlagPipe set_mac line, control flow and every other statement stay as generated.
from pathlib import Path
R = Path(r'@TTNR_SANDBOX@'); F = R / 'work/tekken-phase40-vu0diag/diagnostic/phase40-vu0/pipeline.inc'
raw = F.read_bytes().decode(); crlf = '\r\n' in raw; s = raw.replace('\r\n', '\n')
a = s.index('static VU0_NATIVE_TARGET Vu0Metrics vu0_native_485CC1C0F513796D_592(){')
b = s.index('static VU0_NATIVE_TARGET Vu0Metrics vu0_native_485CC1C0F513796D(std::uint32_t entry)')
block = s[a:b]; n = block.count('p50_commit_485(r,out);')
assert n > 0 and 'commit_packed' not in block and s[:a].count('p50_commit_485(r,out);') == 0 and s[b:].count('p50_commit_485(r,out);') == 0
new = s[:a] + block.replace('p50_commit_485(r,out);', 'commit_packed(r,out);') + s[b:]
# keep the (now unused) private copies so nothing else moves; silence -Wunused-function for them only
new = new.replace('static void p50_commit_485(Vu0Regs &r, const UpperOut &o) {', '[[maybe_unused]] static void p50_commit_485(Vu0Regs &r, const UpperOut &o) {', 1)
F.write_bytes((new.replace('\n', '\r\n') if crlf else new).encode()); print('replaced', n, 'publications in the 485CC functions')
