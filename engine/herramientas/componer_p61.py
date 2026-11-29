"""GENESIS-II H2: compone la unidad de registro adicional P61 (programas VU1 fuera de la tabla base) a partir de la salida LOCAL de vurecomp,
con el contrato historico de phase61B / Doble Filo A1:
  - namespace gen61; cuerpos vu1_<CLAVE> copiados LITERALMENTE de la salida local (vu1_NNN.cpp de vurecomp, namespace gen -> gen61);
  - const ps2::vu::Program kVuProgramsP61[] = {{0x<CLAVE>ull, vu1_<CLAVE>}, ...};
  - void register_generated_vu_p61() { ps2::vu::register_programs(gen61::kVuProgramsP61, N); }  (llamado por host/window.cpp si P61_VU1_EXTRA=1)
Los programas YA presentes en la tabla base (vu1_table.cpp de la captura base) NO se registran de nuevo (igual que construir_a1.py).
No contiene ni lee codigo historico. Uso: componer_p61.py <gen_local_dir> <vu1_table_base.cpp> <salida.cpp> [orden_claves_coma]"""
import sys, re, pathlib, hashlib
gen, base_table, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3])
base = set(re.findall(r'0x([0-9A-F]{16})ull', base_table.read_text()))
bodies = {}
for f in sorted(gen.glob('vu1_[0-9][0-9][0-9].cpp')):
    t = f.read_text().replace('\r\n', '\n')
    for m in re.finditer(r'^void vu1_([0-9A-F]{16})\(Vu0Regs &r, std::uint8_t \*mem\) \{\n', t, re.M):
        i = m.start(); j = t.find('\nvoid vu1_', i + 10); j = t.rindex('\n}\n') if j < 0 else j
        bodies[m.group(1)] = t[i:j].rstrip() + '\n'
extra = [k for k in (sys.argv[4].split(',') if len(sys.argv) > 4 else sorted(bodies)) if k not in base]
missing = [k for k in extra if k not in bodies]
if missing: raise SystemExit(f'claves pedidas sin cuerpo en la salida local: {missing}')
head = ('// GENESIS-II: programas VU1 adicionales (P61) generados LOCALMENTE por vurecomp desde capturas del usuario. No editar a mano.\n'
        '#include "ps2/vu_ops.hpp"\n\nnamespace gen61 {\n\nusing namespace ps2;\nusing namespace ps2::vuops;\n\n')
table = 'const ps2::vu::Program kVuProgramsP61[] = {\n' + ''.join(f'    {{0x{k}ull, vu1_{k}}},\n' for k in extra) + '};\n\n}\n\n'
reg = f'void register_generated_vu_p61() {{ ps2::vu::register_programs(gen61::kVuProgramsP61, {len(extra)}u); }}\n'
out.write_text(head + '\n'.join(bodies[k] for k in extra) + '\n' + table + reg, encoding='utf-8', newline='\n')
print(out, len(extra), 'programas:', ','.join(extra), hashlib.sha256(out.read_bytes()).hexdigest())
