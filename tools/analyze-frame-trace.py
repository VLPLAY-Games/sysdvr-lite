#!/usr/bin/env python3
"""Classify dock per-frame timestamps without changing playback timing."""
import argparse
import csv
import json
import statistics
from pathlib import Path

def summarize(path):
    with path.open() as stream:
        rows = [tuple(map(int, r)) for r in csv.reader(stream)]
    if len(rows) < 2:
        raise ValueError('Need at least two presented frames')
    if any(b < a or c < b for a,b,c in rows):
        raise ValueError('Non-monotonic frame timestamps')
    work = [(b-a)/1e6 for a,b,c in rows]
    total = [(c-a)/1e6 for a,b,c in rows]
    scanout_wait = [(c-b)/1e6 for a,b,c in rows]
    intervals = [(rows[i][2]-rows[i-1][2])/1e6 for i in range(1,len(rows))]
    long = []
    paired = 0
    for i, gap in enumerate(intervals):
        if gap <= 42: continue
        arrival = (rows[i+1][0]-rows[i][0])/1e6
        short = any(0 < intervals[j] < 25 for j in (i-1,i+1) if 0 <= j < len(intervals))
        if 42 < gap < 58 and short and 25 < arrival < 42:
            paired += 1
        long.append({'index':i+1,'display_ms':gap,'arrival_ms':arrival,
                     'work_ms':work[i+1],'previous_work_ms':work[i],
                     'adjacent_short_interval':short})
    def stats(xs):
        xs=sorted(xs)
        return {'avg':statistics.mean(xs),'p50':statistics.median(xs),
                'p95':xs[int((len(xs)-1)*.95)],'max':max(xs)}
    return {'frames':len(rows),'work_ms':stats(work),'arrival_to_vblank_ms':stats(total),'submission_to_vblank_ms':stats(scanout_wait),
            'display_intervals':len(intervals),'display_gaps_over_42ms':len(long),
            'long_50ms_with_adjacent_short_and_regular_arrival':paired,'long_intervals':long,
            'limit':'Correlation only; no Switch capture timestamp or acoustic latency. '
                    'Presented arrivals omit skipped frames. Regular 33ms arrivals can straddle adjacent 60Hz refresh deadlines.'}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('trace',type=Path)
    print(json.dumps(summarize(p.parse_args().trace),indent=2))
