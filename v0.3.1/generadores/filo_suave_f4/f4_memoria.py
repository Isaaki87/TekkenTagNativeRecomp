"""FILO SUAVE F4 - memoria de proceso (pico de conjunto de trabajo y pico de memoria privada, GetProcessMemoryInfo via ctypes, sin instalar nada)
cand6 frente a cand7, Nieve, salida 1920x1080, 400 cuadros, secuencial. Receta de entorno/cmd = runs/f3aa-NI-S1-C7-r1/recipe.json (bench F4).
Brazos: C6 x1 | C7 x1 | C7 x1+FXAA | C6 (2,4) | C7 (2,4)+FXAA. La VRAM extra del FXAA se calcula (textura w*h*4). Uso: python f4_memoria.py"""
import ctypes, ctypes.wintypes as W, hashlib, json, os, pathlib, subprocess, time
L = pathlib.Path(__file__).resolve().parent; O = L.parent
EXE = {'C6': O / 'progresivo_f3/build/C6/TekkenTag.exe', 'C7': L / 'build/C7/TekkenTag.exe'}
SHA = {'C6': '75d7bc0b', 'C7': '1eae89cb'}
for k, p in EXE.items(): assert hashlib.sha256(p.read_bytes()).hexdigest().startswith(SHA[k])
class PMC(ctypes.Structure):
    _fields_ = [('cb', W.DWORD), ('PageFaultCount', W.DWORD), ('PeakWorkingSetSize', ctypes.c_size_t), ('WorkingSetSize', ctypes.c_size_t),
                ('QuotaPeakPagedPoolUsage', ctypes.c_size_t), ('QuotaPagedPoolUsage', ctypes.c_size_t), ('QuotaPeakNonPagedPoolUsage', ctypes.c_size_t),
                ('QuotaNonPagedPoolUsage', ctypes.c_size_t), ('PagefileUsage', ctypes.c_size_t), ('PeakPagefileUsage', ctypes.c_size_t)]
psapi = ctypes.WinDLL('psapi'); k32 = ctypes.WinDLL('kernel32')
rc = json.loads((L / 'runs/f3aa-NI-S1-C7-r1/recipe.json').read_text())
out = {}
for name, b, extra in (('C6_x1', 'C6', {}), ('C7_x1', 'C7', {}), ('C7_x1_fxaa', 'C7', {'PS2_FXAA': '1'}), ('C6_2x4', 'C6', {'PS2_SCALE': '2x4'}), ('C7_2x4_fxaa', 'C7', {'PS2_SCALE': '2x4', 'PS2_FXAA': '1'})):
    env = {k: v for k, v in os.environ.items() if not k.startswith('PS2_')}; env.update(rc['env']); env.update(extra); env['PS2_OUTPUT_SIZE'] = '1920x1080'
    cmd = list(rc['cmd']); cmd[0] = str(EXE[b]); cmd[cmd.index('--run') + 1] = '400'
    d = L / 'memoria' / name; d.mkdir(parents=True, exist_ok=True)
    with open(d / 'stderr.log', 'w', errors='replace') as fe:
        p = subprocess.Popen(cmd, env=env, cwd=str(O / 'progresivo_f3/paquete/TekkenTagNativeRecomp-v0.2.0-cand6-PROG-win64/bin'), stdout=subprocess.DEVNULL, stderr=fe)
        h = k32.OpenProcess(0x1000 | 0x0400, False, p.pid); pm = PMC(); pm.cb = ctypes.sizeof(PMC); best = (0, 0)
        while p.poll() is None:
            if psapi.GetProcessMemoryInfo(h, ctypes.byref(pm), pm.cb): best = (max(best[0], pm.PeakWorkingSetSize), max(best[1], pm.PeakPagefileUsage))
            time.sleep(0.5)
        if psapi.GetProcessMemoryInfo(h, ctypes.byref(pm), pm.cb): best = (max(best[0], pm.PeakWorkingSetSize), max(best[1], pm.PeakPagefileUsage))
        k32.CloseHandle(h)
    fx = [l for l in (d / 'stderr.log').read_text(errors='replace').splitlines() if l.startswith('[fxaa]')]
    out[name] = {'rc': p.returncode, 'pico_ws_MB': round(best[0] / 2**20, 1), 'pico_privada_MB': round(best[1] / 2**20, 1), 'fxaa': fx[-1:]}
    print(name, out[name], flush=True)
out['vram_textura_fxaa_1080p_MB'] = round(1920 * 1080 * 4 / 2**20, 2)
(L / 'evidencia/memoria.json').write_text(json.dumps(out, indent=1, ensure_ascii=False))
