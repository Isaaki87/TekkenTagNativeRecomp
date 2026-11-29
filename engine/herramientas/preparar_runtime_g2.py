"""GENESIS-II H1: runtime exploratorio = runtime de captura de GENESIS (raiz a6189b9 + registro de cuadro VU0/VU1, preparar_runtime_captura.py)
+ SEGUNDO MANDO automatizado (--press2), limitado al sistema de entradas del host:
  - host/main.cpp: nueva opcion '--press2 frame:boton[+boton][:cuadros]' (misma sintaxis y parser que --press).
  - runtime/include/ps2/system.hpp: Options::presses2.
  - runtime/src/system.cpp (apply_presses): si hay --press2, el puerto 2 queda CONECTADO desde el cuadro 0 (equivale a encender la consola con
    dos mandos) y sus botones se fijan con iop::sio2::set_buttons(1, mascara), igual que el puerto 1 con --press.
No toca memoria guest, logica de combate, luchadores, seleccion de escenarios, temporizacion guest ni RNG.
Uso: python -I preparar_runtime_g2.py <destino>   (falla si el destino existe o un ancla no aparece exactamente una vez)"""
import sys, subprocess, pathlib, hashlib
H = pathlib.Path(__file__).resolve().parent; D = pathlib.Path(sys.argv[1])
subprocess.run([sys.executable, '-I', str(H / 'genesis/preparar_runtime_captura.py'), str(D)], check=True)
def edit(rel, pairs):
    f = D / rel; t = f.read_text(encoding='utf-8')
    for old, new in pairs:
        assert t.count(old) == 1, (rel, old[:60]); t = t.replace(old, new)
    f.write_text(t, encoding='utf-8', newline='\n'); print(rel, hashlib.sha256(f.read_bytes()).hexdigest())
edit('runtime/include/ps2/system.hpp', [('    std::vector<Press> presses;\n', '    std::vector<Press> presses;\n    std::vector<Press> presses2;  // GENESIS-II: segundo mando automatizado (puerto 2)\n')])
edit('host/main.cpp', [('        else if (a == "--axis" && i + 1 < argc) {',
                        '        else if (a == "--press2" && i + 1 < argc) {\n            ps2::Press press;\n            if (!ps2::parse_press(argv[++i], press)) return usage();\n'
                        '            ps2::g_options.presses2.push_back(press);\n        }\n        else if (a == "--axis" && i + 1 < argc) {')])
edit('runtime/src/system.cpp', [('void apply_presses() {\n',
    'void apply_presses() {\n'
    '    if (!g_options.presses2.empty()) {  // GENESIS-II: puerto 2 conectado desde el arranque; solo botones\n'
    '        static bool plugged = false;\n'
    '        if (!plugged) { iop::sio2::set_connected(1, true); plugged = true; }\n'
    '        std::uint16_t mask2 = 0;\n'
    '        for (const Press &p : g_options.presses2)\n'
    '            if (g_frames >= p.frame && g_frames < p.frame + p.frames) mask2 |= p.buttons;\n'
    '        iop::sio2::set_buttons(1, mask2);\n'
    '    }\n')])
