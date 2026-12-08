#!/usr/bin/env python3
"""Summarize diagnostic receiver logs; averages of window p95s are not global p95s."""
import argparse
import json
import re
import statistics
from pathlib import Path


def summarize(text):
    phases = []
    current = None
    for line in text.splitlines():
        mode = re.search(r'^diagnostic video mode: (GPU|NV12)$', line)
        if mode:
            current = {'mode': mode[1], 'work': [], 'vblank': [], 'display': [], 'input': [], 'fps': []}
            phases.append(current)
        if current is None:
            continue
        patterns = {
            'work': r'video work ms:.*avg ([\d.]+) p95 ([\d.]+)',
            'vblank': r'vblank\) avg ([\d.]+) p50 ([\d.]+) p95 ([\d.]+) max ([\d.]+)',
            'display': r'vblank cadence: ([\d.]+) fps max_interval_ms=([\d.]+) gaps_over_42ms=(\d+)/(\d+)',
            'input': r'video input cadence: max_interval_ms=([\d.]+) gaps_over_42ms=(\d+)/(\d+) queue_before_decode_max_ms=([\d.]+)',
            'fps': r'video interval:.*fps=([\d.]+)',
        }
        for key, pattern in patterns.items():
            match = re.search(pattern, line)
            if match:
                current[key].append(tuple(map(float, match.groups())))
    result = []
    for phase in phases:
        def mean(key, col):
            return statistics.mean(row[col] for row in phase[key]) if phase[key] else None
        def maximum(key, col):
            return max((row[col] for row in phase[key]), default=None)
        result.append({
            'mode': phase['mode'], 'presentation_windows': len(phase['work']),
            'work_avg_ms': mean('work', 0), 'work_mean_window_p95_ms': mean('work', 1),
            'arrival_to_vblank_avg_ms': mean('vblank', 0),
            'arrival_to_vblank_max_ms': maximum('vblank', 3),
            'display_gaps_over_42ms': int(sum(row[2] for row in phase['display'])),
            'display_intervals': int(sum(row[3] for row in phase['display'])),
            'display_max_interval_ms': maximum('display', 1),
            'input_gaps_over_42ms': int(sum(row[1] for row in phase['input'])),
            'input_intervals': int(sum(row[2] for row in phase['input'])),
            'input_max_interval_ms': maximum('input', 0),
            'queue_before_decode_max_ms': maximum('input', 3),
            'decode_fps_min': min((row[0] for row in phase['fps']), default=None),
            'decode_fps_max': maximum('fps', 0),
        })
    counters = [line for line in text.splitlines() if any(key in line for key in (
        'underruns=', 'shown=', 'audio_queue_overflows=', 'skipped_obsolete_present=',
        'audio_reanchors=', 'diagnostic exit:'))]
    exits = re.findall(r'diagnostic exit:.*rc=(\d+)', text)
    required_counters = ('failed', 'underruns', 'write_errors', 'audio_queue_overflows')
    errors = re.findall(r'(?:failed|underruns|write_errors|audio_queue_overflows)=(\d+)', text)
    complete_counters = all(re.search(r'\b' + key + r'=\d+', text) for key in required_counters)
    return {'phases': result, 'counters': counters,
            'session_finished': bool(exits),
            'session_error_counters_zero': bool(exits) and complete_counters and all(x == '0' for x in exits + errors),
            'nv12_commit_rejections': text.count('NV12 commit rejected'),
            'limitations': '150-presentation and 10-second input windows have different boundaries; '
                          'incomplete final windows are absent. These are dock-side measurements, '
                          'not full capture-to-panel or acoustic audio latency.'}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    args = parser.parse_args()
    print(json.dumps(summarize(args.log.read_text()), indent=2))
