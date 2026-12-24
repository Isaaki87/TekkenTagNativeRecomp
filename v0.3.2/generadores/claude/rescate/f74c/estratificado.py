# Claude rescate F74C - F74 vs F61E per-run medians (and means) in Practice across the three campaigns that compared them
# (runs_f74p = F74 short A/B, runs_f74bp = F74B, runs_f74c = F74C), stratified by campaign: per-campaign difference, inverse-variance
# weighted pooled difference with its 95 % CI, stratified bootstrap (resampling runs within each campaign) and a stratified
# permutation test (labels permuted within each campaign). All runs kept.
import json, re, math, random, statistics as st, sys
from pathlib import Path
RS = Path(__file__).parent.parent; rng = random.Random(7404)
CAMPS = sys.argv[1:] or ['runs_f74p', 'runs_f74bp', 'runs_f74c']   # F74D: pass the four campaigns explicitly
OUTF = RS / CAMPS[-1] / ('f74c_stratified.json' if len(CAMPS) == 3 else f'stratified_{len(CAMPS)}camp.json')
def per_run(c, tag, m):
    v = []
    for r in json.loads((RS / c / 'results.json').read_text()):
        if r['tag'] != tag: continue
        ms = list(map(float, re.search(r'\[bench\] frame-ms([^\n]+)', (RS / c / f"{r['i']:02d}-{tag}-long.log").read_text(errors='replace'))[1].split()))
        v.append(st.median(ms) if m == 'median' else st.mean(ms))
    return v
out = {}
for m in ('median', 'mean'):
    S = {c: (per_run(c, 'f61e', m), per_run(c, 'f74_candidate', m)) for c in CAMPS}
    rows = {}; w = num = 0
    for c, (x, y) in S.items():
        d = st.mean(y) - st.mean(x); se2 = st.variance(x) / len(x) + st.variance(y) / len(y); rows[c] = {'n': [len(x), len(y)], 'diff': round(d, 3), 'se': round(math.sqrt(se2), 3)}
        w += 1 / se2; num += d / se2
    pooled = num / w; se = math.sqrt(1 / w)
    bs = []
    for _ in range(20000):
        t = sum((st.mean([rng.choice(y) for _ in y]) - st.mean([rng.choice(x) for _ in x])) * len(x + y) for x, y in S.values()) / sum(len(x + y) for x, y in S.values()); bs.append(t)
    bs.sort()
    obs = sum((st.mean(y) - st.mean(x)) * len(x + y) for x, y in S.values()) / sum(len(x + y) for x, y in S.values()); k = 0
    for _ in range(20000):
        t = 0
        for x, y in S.values():
            a = x + y; rng.shuffle(a); t += (st.mean(a[len(x):]) - st.mean(a[:len(x)])) * len(a)
        k += abs(t / sum(len(x + y) for x, y in S.values())) >= abs(obs) - 1e-12
    out[m] = {'per_campaign': rows, 'ivw_pooled_diff': round(pooled, 3), 'ivw_ci95': [round(pooled - 1.96 * se, 3), round(pooled + 1.96 * se, 3)],
              'size_weighted_diff': round(obs, 3), 'stratified_bootstrap_ci95': [round(bs[500], 3), round(bs[19499], 3)], 'stratified_perm_p': round(k / 20000, 4)}
OUTF.write_text(json.dumps(out, indent=1)); print(json.dumps(out, indent=1))
