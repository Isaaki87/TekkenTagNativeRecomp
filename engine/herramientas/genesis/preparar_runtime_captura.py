"""GENESIS: prepara <destino> = copia del arbol de runtime de la raiz a6189b9 (herramientas/raiz_a6189b9, exportado con git archive, LF) +
registro de CUADRO de solo lectura en los observadores existentes (no altera el estado guest):
  - VU0 (Vu0Observation, PS2_VU0_RECORD): primera llamada de cada (imagen, entrada) -> <dir>/vu0_registro.tsv: clave, entrada, cuadro guest
  - VU1 (PS2_VU_RECORD): primera grabacion de cada imagen -> <dir>/vu1_registro.tsv: nombre, cuadro guest
Uso: python -I preparar_runtime_captura.py <destino>   (falla si el destino existe o si un ancla no aparece exactamente una vez)"""
import sys, shutil, pathlib, hashlib
H = pathlib.Path(__file__).resolve().parent; S = H / 'raiz_a6189b9'; D = pathlib.Path(sys.argv[1])
shutil.copytree(S, D)
f = D / 'runtime/src/vu_micro.cpp'; t = f.read_text(encoding='utf-8')
def rep(old, new):
    global t
    assert t.count(old) == 1, old[:60]
    t = t.replace(old, new)
rep('struct Vu0Observation {', 'namespace genesis_obs { std::uint64_t frame(); }\nstruct Vu0Observation {')
rep('++row->calls;\n', '++row->calls;\n        if(row->calls==1){std::ofstream(std::filesystem::path(path)/"vu0_registro.tsv",std::ios::app)<<std::hex<<std::uppercase<<key<<std::dec<<"\\t"<<(entry&4095)<<"\\t"<<genesis_obs::frame()<<"\\n";}\n')
rep('            std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(g_vu1_code), 16384);\n        }\n',
    '            std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(g_vu1_code), 16384);\n'
    '            std::ofstream(std::filesystem::path(record) / "vu1_registro.tsv", std::ios::app) << name << "\\t" << genesis_obs::frame() << "\\n";\n        }\n')
t += '\nnamespace ps2 { std::uint64_t frame_count(); }\nnamespace ps2::vu { namespace { namespace genesis_obs { std::uint64_t frame() { return ps2::frame_count(); } } } }\n'
f.write_text(t, encoding='utf-8', newline='\n')
print('vu_micro.cpp', hashlib.sha256(f.read_bytes()).hexdigest())
