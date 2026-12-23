# Claude rescate F71 - reproducible sweep of the SPSC bench. Each configuration runs <exe> into runs/<name>/ and the summary lines
# are appended to runs/sweep.json (command line included). Usage: sweep.py <exe> <name>=<k=v,k=v,...> [...]
import subprocess, sys, json, re, datetime
from pathlib import Path
HERE = Path(__file__).parent; exe = HERE / sys.argv[1]
res_p = HERE / 'runs/sweep.json'; res = json.loads(res_p.read_text()) if res_p.exists() else []
for spec in sys.argv[2:]:
    name, kv = spec.split('=', 1); args = [a for a in kv.split(',') if a]
    d = HERE / 'runs' / name; d.mkdir(parents=True, exist_ok=False)
    cmd = [str(exe), str(d)] + args; t0 = datetime.datetime.now().isoformat()
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=3600)
    (d / 'stdout.txt').write_text(r.stdout + r.stderr)
    m = re.search(r'FULL_TIMEOUT_WITH_WORK (\d+)', r.stdout); l = re.search(r'late_1_45ms (\d+)', r.stdout); mx = re.search(r'max_latency_ms ([\d.]+)', r.stdout)
    row = {'name': name, 'exe': exe.name, 'cmd': cmd, 'started': t0, 'rc': r.returncode, 'full_timeout_with_work': int(m[1]) if m else None, 'late_1_45': int(l[1]) if l else None,
           'max_latency_ms': float(mx[1]) if mx else None, 'stdout': r.stdout.strip().splitlines()}
    res.append(row); res_p.write_text(json.dumps(res, indent=1))
    print(name, 'rc', r.returncode, 'FULL', row['full_timeout_with_work'], 'late', row['late_1_45'], 'max_lat', row['max_latency_ms'], '|', (r.stdout.strip().splitlines() or [''])[1][:120], flush=True)
