# Claude rescate host diagnostic - generates window_p70.cpp = F61E host/window.cpp (work/tekken-phase62b-alpha, read only;
# identical to the F61E object modulo the anonymous-namespace hash) + P70_TRACE hooks (compiled in only with -DP70_TRACE=1).
from pathlib import Path
import hashlib
HERE = Path(__file__).parent; SRC = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase62b-alpha/host/window.cpp')
NL = chr(10)
s = SRC.read_text()
def rep(old, new):
    global s
    assert s.count(old) == 1, old; s = s.replace(old, new)
rep('#include <psapi.h>' + NL, '#include <psapi.h>' + NL + '#if defined(P70_TRACE) && P70_TRACE' + NL + '#include <dwmapi.h>' + NL + '#endif' + NL)
rep('// the keyboard drives the first controller port', '#if defined(P70_TRACE) && P70_TRACE' + NL + (HERE / 'p70_trace.inc').read_text() + '#endif' + NL + '// the keyboard drives the first controller port')
rep('    ps2::g_options.on_vblank = [] {' + NL, '    ps2::g_options.on_vblank = [] {' + NL + (HERE / 'p70_vblank.inc').read_text())
rep('    const std::function<void(const std::uint32_t *, std::uint32_t, std::uint32_t)> copy = show_pixels, none;' + NL + '    while (!done.load()) {' + NL,
    '    const std::function<void(const std::uint32_t *, std::uint32_t, std::uint32_t)> copy = show_pixels, none;' + NL + (HERE / 'p70_loop.inc').read_text())
rep('    p57::init();' + NL, '    p57::init();' + NL + '#if defined(P70_TRACE) && P70_TRACE' + NL + '    p70::init();' + NL + '#endif' + NL)
rep('    p59::dump();' + NL + '#endif' + NL + '#endif' + NL, '    p59::dump();' + NL + '#endif' + NL + '#endif' + NL + '#if defined(P70_TRACE) && P70_TRACE' + NL + '    p70::dump();' + NL + '#endif' + NL)
(HERE / 'window_p70.cpp').write_text(s, newline=NL)
print('source', hashlib.sha256(SRC.read_bytes()).hexdigest(), 'out', hashlib.sha256((HERE / 'window_p70.cpp').read_bytes()).hexdigest())
