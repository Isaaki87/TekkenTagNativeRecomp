# Claude rescate F72 - joins each VU sleep >= 40 ms with posts during it (p70_queue.csv, bench window) with the producer gap log
# (p72_gaps.csv): the latest gap event that started before the sleep's notify-wait window. Reports the gap length, whether that post
# took a set consumer flag, and the delay between that post's fetch_add and the start of the sleep. Usage: gap_join.py <trace dir>...
import csv, sys, json
from pathlib import Path
for d in map(Path, sys.argv[1:]):
    F = float(dict(l.split() for l in (d / 'p70_meta.txt').read_text().splitlines())['qpc_frequency'])
    tl = list(csv.DictReader((d / 'timeline_all.csv').open())); ee = {int(r['frame']): r for r in csv.DictReader((d / 'p70_ee.csv').open())}
    t_lo, t_hi = int(ee[int(tl[0]['frame']) - 1]['t_hook']), int(ee[int(tl[-1]['frame'])]['t_hook'])
    sl = [r for r in csv.DictReader((d / 'p70_queue.csv').open()) if r['ring'] == 'vu' and int(r['posts_during']) > 0 and (int(r['t1']) - int(r['t0'])) / F * 1000 >= 40 and t_lo <= int(r['t0']) <= t_hi]
    gp = [r for r in csv.DictReader((d / 'p72_gaps.csv').open())]
    rows = []
    for s in sl:
        t0 = int(s['t0'])
        cand = [g for g in gp if int(g['t']) <= t0 + int(0.2e-3 * F) and int(g['t']) + int(g['gap_ticks']) >= t0 - int(0.05e-3 * F)]   # gap window overlapping the sleep start
        best = max(cand, key=lambda g: int(g['gap_ticks'])) if cand else None
        rows.append({'sleep_ms': round((int(s['t1']) - t0) / F * 1000, 2), 'posts': int(s['posts_during']),
                     'gap_us': round(int(best['gap_ticks']) / F * 1e6, 1) if best else None, 'flag_taken': int(best['flag_taken']) if best else None, 'stale': int(best['stale']) if best else None,
                     'gap_start_before_sleep_us': round((t0 - int(best['t'])) / F * 1e6, 1) if best else None})
    hit = sum(1 for r in rows if r['gap_us'] is not None and r['flag_taken'] == 1)
    print(d.name, 'VU sleeps>=40ms with work', len(rows), '| with an overlapping producer gap whose exchange took the flag:', hit)
    for r in rows: print('   ', r)
    (d / 'gap_join.json').write_text(json.dumps(rows, indent=1))
