# Claude rescate F74 - short interleaved A/B F61E vs F74 candidate (uninstrumented builds). Per run: [bench] intervals (mean, median,
# P95, P99, > 16.67 / 20 / 25 ms, max), EE idle from the window title, guest end frame / cycles, return code. Per metric: difference of
# means F74 - F61E with a 95 % bootstrap CI over runs (20 000 draws, fixed seed) and the exact two-sided permutation p (4 + 4 runs:
# 70 partitions, minimum p 0.029). Nothing is dropped. Usage: ab_f74.py <campaign dir>
import sys, re, json, random, itertools, statistics as st
from pathlib import Path
RS = Path(__file__).parent.parent; D = RS / sys.argv[1]
res = json.loads((D / 'results.json').read_text()); q = lambda x, p: sorted(x)[int(p * (len(x) - 1))]
runs = {'f61e': [], 'f74_candidate': []}
for r in res:
    t = (D / f"{r['i']:02d}-{r['tag']}-long.log").read_text(errors='replace')
    ms = list(map(float, re.search(r'\[bench\] frame-ms([^\n]+)', t)[1].split())); idle = [int(x) for x in re.findall(r'idle emu (\d+)%', t)][1:]
    runs[r['tag']].append({'i': r['i'], 'mean': st.mean(ms), 'median': st.median(ms), 'p95': q(ms, .95), 'p99': q(ms, .99), 'gt1667': sum(v > 16.6667 for v in ms), 'gt20': sum(v > 20 for v in ms),
                           'gt25': sum(v > 25 for v in ms), 'max': max(ms), 'idle_emu': st.mean(idle) if idle else None, 'guest': (r['end_frame'], r['cycles']), 'rc': r['rc']})
rng = random.Random(74)
def boot(x, y, n=20000):
    v = sorted(st.mean([rng.choice(y) for _ in y]) - st.mean([rng.choice(x) for _ in x]) for _ in range(n)); return round(v[int(.025 * n)], 3), round(v[int(.975 * n)], 3)
def perm(x, y):
    a = x + y; obs = abs(st.mean(y) - st.mean(x)); k = tot = 0
    for c in itertools.combinations(range(len(a)), len(x)):
        xs = [a[i] for i in c]; ys = [a[i] for i in range(len(a)) if i not in c]; tot += 1; k += abs(st.mean(ys) - st.mean(xs)) >= obs - 1e-12
    return round(k / tot, 4)
out = {'campaign': sys.argv[1], 'runs': runs, 'effects': {}}
for m in ('mean', 'median', 'p95', 'p99', 'gt1667', 'gt20', 'gt25', 'max', 'idle_emu'):
    x = [r[m] for r in runs['f61e']]; y = [r[m] for r in runs['f74_candidate']]
    out['effects'][m] = {'f61e': [round(v, 3) for v in x], 'f74': [round(v, 3) for v in y], 'f61e_mean': round(st.mean(x), 3), 'f74_mean': round(st.mean(y), 3), 'diff': round(st.mean(y) - st.mean(x), 3), 'ci95': boot(x, y), 'perm_p': perm(x, y)}
out['guest'] = sorted({(r['guest'], r['rc']) for v in runs.values() for r in v})
(D / 'f74_ab.json').write_text(json.dumps(out, indent=1))
print(sys.argv[1], 'guest/rc', out['guest'])
for m, e in out['effects'].items(): print(f"{m:9s} F61E {e['f61e']} | F74 {e['f74']} | diff {e['diff']} CI95 {e['ci95']} perm p {e['perm_p']}")
