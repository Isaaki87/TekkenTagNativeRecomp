# Claude rescate F74B - final A/B F61E vs F74 candidate (uninstrumented). Per scenario: the F74B campaign alone and pooled with the
# F74 short A/B (all runs kept). Per run: mean, median, P95, P99, > 20 / > 25 ms, max, guest end frame / cycles, rc. Per metric:
# difference of means F74 - F61E, 95 % bootstrap CI over runs (20 000 draws, fixed seed), Hedges' g (standardised effect size), and
# a two-sided permutation p (exact when <= 1e5 partitions, otherwise 100 000 random permutations).
# Usage: ab_f74b.py <scenario name> <campaign dir> [<campaign dir> ...]   (first dir = F74B campaign)
import sys, re, json, math, random, itertools, statistics as st
from pathlib import Path
RS = Path(__file__).parent.parent; name = sys.argv[1]; camps = sys.argv[2:]
q = lambda x, p: sorted(x)[int(p * (len(x) - 1))]
def load(c):
    rows = {'f61e': [], 'f74_candidate': []}
    for r in json.loads((RS / c / 'results.json').read_text()):
        t = (RS / c / f"{r['i']:02d}-{r['tag']}-long.log").read_text(errors='replace'); ms = list(map(float, re.search(r'\[bench\] frame-ms([^\n]+)', t)[1].split()))
        rows[r['tag']].append({'camp': c, 'i': r['i'], 'mean': st.mean(ms), 'median': st.median(ms), 'p95': q(ms, .95), 'p99': q(ms, .99), 'gt20': sum(v > 20 for v in ms), 'gt25': sum(v > 25 for v in ms),
                               'max': max(ms), 'guest': (r['end_frame'], r['cycles']), 'rc': r['rc'], 'errors': len(re.findall(r'(?i)\b(error|exception|assert|fatal)\b', t))})
    return rows
rng = random.Random(741)
def boot(x, y, n=20000):
    v = sorted(st.mean([rng.choice(y) for _ in y]) - st.mean([rng.choice(x) for _ in x]) for _ in range(n)); return round(v[int(.025 * n)], 3), round(v[int(.975 * n)], 3)
def hedges(x, y):
    nx, ny = len(x), len(y); sp = math.sqrt(((nx - 1) * st.variance(x) + (ny - 1) * st.variance(y)) / (nx + ny - 2)) if nx + ny > 2 else 0
    return round((st.mean(y) - st.mean(x)) / sp * (1 - 3 / (4 * (nx + ny) - 9)), 2) if sp else 0.0
def perm(x, y):
    a = x + y; obs = abs(st.mean(y) - st.mean(x)); k = tot = 0
    if math.comb(len(a), len(x)) <= 100000:
        for c in itertools.combinations(range(len(a)), len(x)):
            s = set(c); xs = [a[i] for i in c]; ys = [a[i] for i in range(len(a)) if i not in s]; tot += 1; k += abs(st.mean(ys) - st.mean(xs)) >= obs - 1e-12
    else:
        for _ in range(100000):
            b = a[:]; rng.shuffle(b); tot += 1; k += abs(st.mean(b[len(x):]) - st.mean(b[:len(x)])) >= obs - 1e-12
    return round(k / tot, 4)
def effects(rows):
    e = {}
    for m in ('mean', 'median', 'p95', 'p99', 'gt20', 'gt25', 'max'):
        x = [r[m] for r in rows['f61e']]; y = [r[m] for r in rows['f74_candidate']]
        e[m] = {'n': [len(x), len(y)], 'f61e': [round(v, 3) for v in x], 'f74': [round(v, 3) for v in y], 'f61e_mean': round(st.mean(x), 3), 'f74_mean': round(st.mean(y), 3),
                'diff': round(st.mean(y) - st.mean(x), 3), 'ci95': boot(x, y), 'hedges_g': hedges(x, y), 'perm_p': perm(x, y)}
    return e
first = load(camps[0]); pooled = {'f61e': [], 'f74_candidate': []}
for c in camps:
    for k, v in load(c).items(): pooled[k] += v
out = {'scenario': name, 'campaigns': camps, 'f74b_only': effects(first), 'pooled': effects(pooled),
       'guest_rc_errors': sorted({(r['guest'], r['rc'], r['errors']) for v in pooled.values() for r in v})}
(RS / camps[0] / 'f74b_ab.json').write_text(json.dumps(out, indent=1))
print(name, 'guest/rc/error-lines', out['guest_rc_errors'])
for part in ('f74b_only', 'pooled'):
    print('--', part)
    for m, e in out[part].items(): print(f"  {m:7s} n {e['n']} F61E {e['f61e']} | F74 {e['f74']} | diff {e['diff']} CI95 {e['ci95']} g {e['hedges_g']} p {e['perm_p']}")
