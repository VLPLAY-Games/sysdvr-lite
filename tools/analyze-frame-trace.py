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
    if any(len(r) not in (3,12) for r in rows) or len({len(r) for r in rows}) != 1:
        raise ValueError('Expected consistent 3-column legacy or 12-column stage trace')
    raw_rows=rows
    rows=[r[:3] for r in raw_rows]
    if any(b < a or c < b for a,b,c in rows):
        raise ValueError('Non-monotonic frame timestamps')
    work = [(b-a)/1e6 for a,b,c in rows]
    total = [(c-a)/1e6 for a,b,c in rows]
    scanout_wait = [(c-b)/1e6 for a,b,c in rows]
    intervals = [(rows[i][2]-rows[i-1][2])/1e6 for i in range(1,len(rows))]
    long = []
    paired = 0
    boundary_groups = {'arrival_over_42ms':0, 'submission_over_42ms_with_regular_arrival':0,
                       'refresh_boundary_with_arrival_and_submission_at_most_42ms':0}
    for i, gap in enumerate(intervals):
        if gap <= 42: continue
        arrival = (rows[i+1][0]-rows[i][0])/1e6
        submission = (rows[i+1][1]-rows[i][1])/1e6
        work_delta = work[i+1]-work[i]
        wait_delta = scanout_wait[i+1]-scanout_wait[i]
        category = ('arrival_over_42ms' if arrival > 42 else
                    'submission_over_42ms_with_regular_arrival' if submission > 42 else
                    'refresh_boundary_with_arrival_and_submission_at_most_42ms')
        boundary_groups[category] += 1
        short = any(0 < intervals[j] < 25 for j in (i-1,i+1) if 0 <= j < len(intervals))
        if 42 < gap < 58 and short and 25 < arrival < 42:
            paired += 1
        long.append({'index':i+1,'display_ms':gap,'arrival_ms':arrival,
                     'submission_interval_ms':submission,'work_delta_ms':work_delta,
                     'vblank_wait_delta_ms':wait_delta,'boundary_category':category,
                     'work_ms':work[i+1],'previous_work_ms':work[i],
                     'adjacent_short_interval':short})
    def stats(xs):
        xs=sorted(xs)
        return {'avg':statistics.mean(xs),'p50':statistics.median(xs),
                'p95':xs[int((len(xs)-1)*.95)],'max':max(xs)}
    result = {'frames':len(rows),'work_ms':stats(work),'arrival_to_vblank_ms':stats(total),'submission_to_vblank_ms':stats(scanout_wait),
            'display_intervals':len(intervals),'display_gaps_over_42ms':len(long),
            'long_50ms_with_adjacent_short_and_regular_arrival':paired,'long_intervals':long,
            'long_interval_boundary_groups':boundary_groups,
            'interval_identity':'display interval = arrival interval + change in work duration + change in submission-to-vblank wait. Categories locate observed timing boundaries, not root causes.',
            'limit':'Correlation only; no Switch capture timestamp or acoustic latency. '
                    'Presented arrivals omit skipped frames. Regular 33ms arrivals can straddle adjacent 60Hz refresh deadlines.'}

    if len(raw_rows[0])==12:
        names=('usb_read_span','parser','enqueue','queue','prepare','decode','present_queue','render_submit','vblank_wait')
        stages={name:[] for name in names}
        renderers={}
        for r in raw_rows:
            # Wire columns retain arrival,submit,vblank as the first three.
            ns=(r[3],r[0],r[4],r[5],r[6],r[7],r[8],r[9],r[1],r[2])
            if not ns[0] or any(b<a for a,b in zip(ns,ns[1:])):
                raise ValueError('Non-monotonic or missing stage timestamps')
            for name,a,b in zip(names,ns,ns[1:]):stages[name].append((b-a)/1e6)
            mode={1:'GPU',2:'NV12'}.get(r[11],'unknown')
            renderers[mode]=renderers.get(mode,0)+1
        result['stages_ms']={name:stats(values) for name,values in stages.items()}
        result['renderer_frames']=renderers
        result['arrival_boundary']='Completion of the host USB read containing the packet tail; not capture/encoder time.'
        result['usb_read_span_boundary']='Difference between first and final contributing host read completions; excludes device-side waiting before the first completed read.'
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('trace',type=Path)
    print(json.dumps(summarize(p.parse_args().trace),indent=2))
