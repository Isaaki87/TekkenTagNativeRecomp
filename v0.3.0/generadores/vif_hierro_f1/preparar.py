"""VIF DE HIERRO F1 - genera copias de laboratorio de vif.cpp (V1) y dmac.cpp (V2+V3) desde work/tekken-phase44-profile (solo lectura;
receta F74 reproducida exacta: evidencia/repro_*.json + comparacion normalizada 0 lineas).
V1 (vif.cpp): rol de hilo, sombra y Unit& se resuelven UNA vez por llamada a run()/transfer() y se pasan en un Ctx a data_words/execute/unpack/run_vu.
    Exacto: role() es thread_local y constante por hilo; vu_active() = capacity_!=0, fijado por start_vu_thread() antes de crear el hilo de
    emulacion (window.cpp) y nunca se detiene; state()/shadow() son funciones puras de (unit, rol, vu_active).
V2 (dmac.cpp): spr_to_ram y run_interleave(ch8) comprueban g_watch_on una vez; si esta activo se ejecuta el bucle original literal (mismo registro y orden).
    Si no, el mismo bucle por qword sin la llamada a watch_span (que no haria nada). Sin agrupar memcpy (evita riesgo de solapamiento SPR->SPR).
V3 (dmac.cpp): deliver ch9 (toSPR) con origen en RAM copia RAM->SPR directo por qword (mismas direcciones y orden que el buffer intermedio;
    RAM y SPR son arrays distintos, sin solapamiento). Origen SPR o canales 0/1/2: ruta original literal.
V4 (diag, -DVIFH_DIAG): contadores de bytes/llamadas de copias por sitio, impresos cada 2^14 transferencias VIF1 (atexit no corre en este exe)."""
import pathlib
L = pathlib.Path(__file__).resolve().parent; W = L.parents[1] / 'work/tekken-phase44-profile/runtime/src'
def sub(s, a, b, n=1):
    assert s.count(a) == n, (a[:70], s.count(a)); return s.replace(a, b)
v = (W / 'vif.cpp').read_text(encoding='utf-8')
v = sub(v, 'Unit &state(int unit) { return unit == 1 && on_vu_thread() ? g_vu_side : g_units[unit]; }\n',
 'Unit &state(int unit) { return unit == 1 && on_vu_thread() ? g_vu_side : g_units[unit]; }\n'
 '// VIF DE HIERRO F1, V1: contexto resuelto una vez por paquete (rol de hilo constante; vu_active fijado antes del hilo de emulacion)\n'
 'struct Ctx { Unit &u; bool vu; bool sh; };\n'
 'inline Ctx make_ctx(int unit) { const bool vu = on_vu_thread(); return Ctx{unit == 1 && vu ? g_vu_side : g_units[unit], vu, unit == 1 && !vu && gs::queue::vu_active()}; }\n'
 '#ifdef VIFH_DIAG\n'
 'unsigned long long g_d_tr[2], g_d_trq[2], g_d_pend[2], g_d_pendb[2], g_d_erase[2], g_d_eraseb[2], g_d_post, g_d_postb, g_d_cmds[2];\n'
 'void diag_print() { std::fprintf(stderr, "[vifh-diag] tr0 %llu q0 %llu tr1 %llu q1 %llu cmds0 %llu cmds1 %llu pend_copias %llu/%llu B %llu/%llu erase %llu/%llu B %llu/%llu post_vu %llu B %llu\\n",\n'
 '  g_d_tr[0], g_d_trq[0], g_d_tr[1], g_d_trq[1], g_d_cmds[0], g_d_cmds[1], g_d_pend[0], g_d_pend[1], g_d_pendb[0], g_d_pendb[1], g_d_erase[0], g_d_erase[1], g_d_eraseb[0], g_d_eraseb[1], g_d_post, g_d_postb); }\n'
 '#endif\n')
v = sub(v, 'void run_vu(int unit, std::uint32_t address) {\n    Unit &u = state(unit);', 'void run_vu(const Ctx &x, int unit, std::uint32_t address) {\n    Unit &u = x.u;')
v = sub(v, '        if (shadow(unit)) return;\n        vu::set_tops(1, u.top, u.itop);', '        if (x.sh) return;\n        vu::set_tops(1, u.top, u.itop);')
v = sub(v, 'void unpack(int unit, std::uint32_t cmd, const std::uint32_t *data) {\n    Unit &u = state(unit);\n    const bool dry = shadow(unit);',
           'void unpack(const Ctx &x, int unit, std::uint32_t cmd, const std::uint32_t *data) {\n    Unit &u = x.u;\n    const bool dry = x.sh;')
v = sub(v, 'std::uint32_t data_words(int unit, std::uint32_t cmd) {\n    const Unit &u = state(unit);', 'std::uint32_t data_words(const Ctx &x, std::uint32_t cmd) {\n    const Unit &u = x.u;')
v = sub(v, 'void execute(int unit, std::uint32_t cmd, const std::uint32_t *data) {\n    Unit &u = state(unit);', 'void execute(const Ctx &x, int unit, std::uint32_t cmd, const std::uint32_t *data) {\n    Unit &u = x.u;')
v = sub(v, '    if (!on_vu_thread()) ++g_commands[unit][op];', '    if (!x.vu) ++g_commands[unit][op];\n#ifdef VIFH_DIAG\n    ++g_d_cmds[unit];\n#endif')
v = sub(v, '    case 0x14: case 0x15: run_vu(unit, imm * 8u); break;\n    case 0x17: run_vu(unit, shadow(unit) ? 0u : vu::tpc(unit)); break;',
           '    case 0x14: case 0x15: run_vu(x, unit, imm * 8u); break;\n    case 0x17: run_vu(x, unit, x.sh ? 0u : vu::tpc(unit)); break;')
v = sub(v, '        if (shadow(unit)) break;\n        std::uint8_t *code', '        if (x.sh) break;\n        std::uint8_t *code')
v = sub(v, '        if (shadow(unit)) gif::scan_signals(2,', '        if (x.sh) gif::scan_signals(2,')
v = sub(v, '        if ((op & 0x60u) == 0x60u) unpack(unit, cmd, data);', '        if ((op & 0x60u) == 0x60u) unpack(x, unit, cmd, data);')
v = sub(v, '        if (!on_vu_thread()) hw::intc_raise(4u + static_cast<unsigned>(unit));', '        if (!x.vu) hw::intc_raise(4u + static_cast<unsigned>(unit));')
v = sub(v, 'std::size_t run(int unit, const std::uint32_t *words, std::size_t count) {\n    Unit &u = state(unit);',
           'std::size_t run(const Ctx &x, int unit, const std::uint32_t *words, std::size_t count) {\n    Unit &u = x.u;')
v = sub(v, '        const std::uint32_t need = data_words(unit, cmd);', '        const std::uint32_t need = data_words(x, cmd);')
v = sub(v, '        execute(unit, cmd, words + start);', '        execute(x, unit, cmd, words + start);')
v = sub(v, 'void process(int unit) {\n    Unit &u = state(unit);\n    const std::size_t pos = run(unit, u.pending.data(), u.pending.size());',
           'void process(const Ctx &x, int unit) {\n    Unit &u = x.u;\n    const std::size_t pos = run(x, unit, u.pending.data(), u.pending.size());\n#ifdef VIFH_DIAG\n    if (pos && pos < u.pending.size()) { ++g_d_erase[unit]; g_d_eraseb[unit] += (u.pending.size() - pos) * 4; }\n#endif')
old_t = v[v.index('void transfer(int unit, const std::uint8_t *data, std::uint32_t qwc) { cost::Scope scope(8);'):v.index('bool stalled(int unit)')]
assert old_t.count('state(unit)') == 1 and old_t.count('shadow(unit)') == 1 and old_t.count('process(unit)') == 1 and old_t.count('run(unit, words, count)') == 1
new_t = (old_t.replace('{ cost::Scope scope(8);\n    if (shadow(unit))', '{ cost::Scope scope(8);\n    const Ctx x = make_ctx(unit);   // V1\n#ifdef VIFH_DIAG\n    ++g_d_tr[unit]; g_d_trq[unit] += qwc; if (x.sh) { ++g_d_post; g_d_postb += qwc * 16; } if (unit == 1 && (g_d_tr[1] & 16383u) == 0) diag_print();\n#endif\n    if (x.sh)')
          .replace('    Unit &u = state(unit);', '    Unit &u = x.u;').replace('run(unit, words, count)', 'run(x, unit, words, count)')
          .replace('    process(unit);', '#ifdef VIFH_DIAG\n    ++g_d_pend[unit]; g_d_pendb[unit] += static_cast<std::size_t>(qwc) * 16;\n#endif\n    process(x, unit);'))
assert new_t.count('make_ctx') == 1 and 'process(x, unit)' in new_t
v = v.replace(old_t, new_t)
v = sub(v, '                process(unit);\n', '                process(make_ctx(unit), unit);   // V1 (escritura FBRST, rara)\n')
assert 'state(unit)' not in v[v.index('void run_vu('):v.index('bool stalled(int unit)')], 'quedan llamadas por comando'
(L / 'src').mkdir(exist_ok=True); (L / 'src/vif.cpp').write_text(v, encoding='utf-8')

d = (W / 'dmac.cpp').read_text(encoding='utf-8')
d = sub(d, '''    if (bytes > room || ch == 9) {
        buffer.resize(bytes);''', '''    if (ch == 9 && !(address & 0x80000000u)) {   // VIF DE HIERRO F1, V3: RAM -> SPR directo (arrays distintos: sin solapamiento)
        for (std::uint32_t i = 0; i < qwc; ++i)
            std::memcpy(g_spr + ((g_ch[9].sadr + i * 16) & (kScratchpadSize - 1)), source(address + i * 16), 16);
        g_ch[9].sadr = (g_ch[9].sadr + qwc * 16) & (kScratchpadSize - 1);
        return;
    }
    if (bytes > room || ch == 9) {
        buffer.resize(bytes);''')
d = sub(d, '''void spr_to_ram(Channel &c, std::uint32_t qwc) {
    const bool wrap = in_ring(c.madr);
    for''', '''void spr_to_ram(Channel &c, std::uint32_t qwc) {
    const bool wrap = in_ring(c.madr);
    if (!g_watch_on) [[likely]] {   // VIF DE HIERRO F1, V2: watch_span no haria nada; mismo bucle sin la llamada
        for (std::uint32_t i = 0; i < qwc; ++i) {
            const std::uint32_t at = wrap ? ring(c.madr + i * 16) : c.madr + i * 16;
            std::memcpy(target(at), g_spr + ((c.sadr + i * 16) & (kScratchpadSize - 1)), 16);
        }
        c.sadr = (c.sadr + qwc * 16) & (kScratchpadSize - 1);
        return;
    }
    for''')
d = sub(d, '''            std::memcpy(target(c.madr), spr, 16);
            watch_span(c.madr, 16, "dma:spr_to_ram");''', '''            std::memcpy(target(c.madr), spr, 16);
            if (g_watch_on) watch_span(c.madr, 16, "dma:spr_to_ram");   // V2''')
(L / 'src/dmac.cpp').write_text(d, encoding='utf-8')
print('ok', len(v), len(d))
