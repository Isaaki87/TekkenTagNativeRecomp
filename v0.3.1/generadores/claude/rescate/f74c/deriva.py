# Claude rescate F74D - (1) within-session drift: per-run median vs run order (OLS slope ms per run, Pearson r, spread first vs last
# third) for every F61E/F74 Practice campaign, all arms together; (2) three-arm contrasts pooled over the two sessions that include
# the layout control (runs_f74c, runs_f74d), stratified by session (size-weighted difference, stratified bootstrap CI, stratified
# permutation p). Writes runs_f74d/f74d_drift_pooled.json. All runs kept.
import json, re, random, statistics as st
from pathlib import Path
RS = Path(__file__).parent.parent; rng = random.Random(7405)
def med(c, r): return st.median(map(float, re.search(r'\[bench\] frame-ms([^\n]+)', (RS / c / f"{r['i']:02d}-{r['tag']}-long.log").read_text(errors='replace'))[1].split()))
out = {'drift': {}, 'pooled_3arm': {}}
for c in ('runs_f74p', 'runs_f74bp', 'runs_f74c', 'runs_f74d'):
    rs = json.loads((RS / c / 'results.json').read_text()); x = [r['i'] for r in rs]; y = [med(c, r) for r in rs]
    mx, my = st.mean(x), st.mean(y); sxy = sum((a - mx) * (b - my) for a, b in zip(x, y)); sxx = sum((a - mx) ** 2 for a in x); syy = sum((b - my) ** 2 for b in y)
    n = len(y); k = n // 3
    out['drift'][c] = {'runs': n, 'slope_ms_per_run': round(sxy / sxx, 4), 'r': round(sxy / (sxx * syy) ** 0.5, 3), 'first_third_mean': round(st.mean(y[:k]), 3), 'last_third_mean': round(st.mean(y[-k:]), 3),
                       'medians_in_order': [(r['tag'], round(v, 3)) for r, v in zip(rs, y)]}
arms = {}
for c in ('runs_f74c', 'runs_f74d'):
    for r in json.loads((RS / c / 'results.json').read_text()): arms.setdefault(c, {}).setdefault(r['tag'], []).append(med(c, r))
for a, b in (('f61e', 'f74c_pad80'), ('f61e', 'f74_candidate'), ('f74c_pad80', 'f74_candidate')):
    S = [(arms[c][a], arms[c][b]) for c in arms]; N = sum(len(x) + len(y) for x, y in S)
    obs = sum((st.mean(y) - st.mean(x)) * (len(x) + len(y)) for x, y in S) / N
    bs = sorted(sum((st.mean([rng.choice(y) for _ in y]) - st.mean([rng.choice(x) for _ in x])) * (len(x) + len(y)) for x, y in S) / N for _ in range(20000))
    k = 0
    for _ in range(20000):
        t = 0
        for x, y in S:
            al = x + y; rng.shuffle(al); t += (st.mean(al[len(x):]) - st.mean(al[:len(x)])) * len(al)
        k += abs(t / N) >= abs(obs) - 1e-12
    out['pooled_3arm'][f'{b} - {a}'] = {'per_session': [round(st.mean(y) - st.mean(x), 3) for x, y in S], 'pooled': round(obs, 3), 'ci95': [round(bs[500], 3), round(bs[19499], 3)], 'perm_p': round(k / 20000, 4)}
(RS / 'runs_f74d/f74d_drift_pooled.json').write_text(json.dumps(out, indent=1))
for c, v in out['drift'].items(): print(c, {k: v[k] for k in ('runs', 'slope_ms_per_run', 'r', 'first_third_mean', 'last_third_mean')})
for k, v in out['pooled_3arm'].items(): print('POOLED median', k, v)
