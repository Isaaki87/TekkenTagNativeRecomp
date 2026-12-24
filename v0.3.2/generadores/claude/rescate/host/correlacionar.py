# Claude rescate host diagnostic - joins the queue sleep log (p70_queue.csv) with the per-frame timeline (timeline_all.csv + p70_ee.csv)
# of one hq70 trace. Classes of >20 ms intervals:
#   A  "VU1 sleep with pending work": a VU-ring sleep >= 40 ms with posts during it overlaps the 4 frames before the long interval
#   B  "pacer hold": no A, and the pacer wait of the previous frame is the largest excess over its median
#   C  other (EE work or post_present block without a long VU sleep)
# Usage: correlacionar.py <trace dir> [<trace dir> ...]   -> prints per-trace and pooled tables, writes correlacion.json next to each trace
import sys, csv, json, statistics as st
from pathlib import Path
pool = {'A': 0, 'B': 0, 'C': 0, 'spikes': 0, 'vu_long_work': 0, 'vu_long_work_followed': 0, 'intervals': 0}
for d in map(Path, sys.argv[1:]):
    F = float(dict(l.split() for l in (d / 'p70_meta.txt').read_text().splitlines())['qpc_frequency'])
    ee = {int(r['frame']): r for r in csv.DictReader((d / 'p70_ee.csv').open())}
    tl = list(csv.DictReader((d / 'timeline_all.csv').open()))
    ev = [r for r in csv.DictReader((d / 'p70_queue.csv').open()) if r['ring'] == 'vu' and (int(r['t1']) - int(r['t0'])) / F * 1000 >= 40 and int(r['posts_during']) > 0]
    lo, hi = int(tl[0]['frame']), int(tl[-1]['frame'])
    t_lo, t_hi = int(ee[lo - 1]['t_hook']), int(ee[hi]['t_hook'])
    ev = [e for e in ev if t_lo <= int(e['t0']) <= t_hi]
    med_pace = st.median(float(r['pace_prev_ms']) for r in tl)
    out = {'trace': str(d), 'intervals': len(tl), 'vu_long_work_in_window': len(ev), 'spikes': []}
    for r in tl:
        f = int(r['frame']); b = float(r['bench_ms'])
        if b <= 20.0: continue
        w0, w1 = int(ee[max(lo - 1, f - 4)]['t_hook']), int(ee[f]['t_hook'])
        hit = [e for e in ev if int(e['t0']) < w1 and int(e['t1']) > w0]
        cls = 'A' if hit else ('B' if float(r['pace_prev_ms']) - med_pace > max(float(r['post_prev_ms']), float(r['work_cpu_ms']) - 13.6, 0) else 'C')
        out['spikes'].append({'frame': f, 'bench_ms': b, 'class': cls, 'post_prev_ms': float(r['post_prev_ms']), 'pace_prev_ms': float(r['pace_prev_ms']), 'work_cpu_ms': float(r['work_cpu_ms']),
                              'vu_sleep_ms': round((int(hit[0]['t1']) - int(hit[0]['t0'])) / F * 1000, 2) if hit else None})
    # each long VU sleep with work: is it followed by a >20 ms interval within the next 4 frames?
    hooks = sorted((int(ee[f]['t_hook']), f) for f in range(lo, hi + 1))
    spk = {s['frame'] for s in out['spikes']}
    fol = 0
    for e in ev:
        nxt = [f for t, f in hooks if t >= int(e['t1'])][:4]
        fol += any(f in spk for f in nxt)
    out['vu_long_work_followed_by_spike'] = fol
    out['classes'] = {c: sum(s['class'] == c for s in out['spikes']) for c in 'ABC'}
    out['class_median_ms'] = {c: (st.median([s['bench_ms'] for s in out['spikes'] if s['class'] == c]) if out['classes'][c] else None) for c in 'ABC'}
    (d / 'correlacion.json').write_text(json.dumps(out, indent=1))
    print(d.name, 'intervals', len(tl), 'spikes>20', len(out['spikes']), out['classes'], 'median ms', out['class_median_ms'], '| vu long sleeps with work', len(ev), 'followed by spike', fol)
    for k in 'ABC': pool[k] += out['classes'][k]
    pool['spikes'] += len(out['spikes']); pool['vu_long_work'] += len(ev); pool['vu_long_work_followed'] += fol; pool['intervals'] += len(tl)
print('POOLED', json.dumps(pool))
