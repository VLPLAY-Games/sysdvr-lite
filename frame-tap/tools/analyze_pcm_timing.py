#!/usr/bin/env python3
"""Summarize packet-completion cadence, not capture or end-to-end latency."""
import csv
import json
import sys
from pathlib import Path

def percentile(values, fraction):
    values = sorted(values)
    if not values:
        return None
    index = (len(values) - 1) * fraction
    low = int(index)
    high = min(low + 1, len(values) - 1)
    return values[low] + (values[high] - values[low]) * (index - low)

def analyze(path):
    with Path(path).open() as source:
        rows = list(csv.DictReader(source))
    if len(rows) < 2:
        raise ValueError('Need at least two audio packets')
    times = [float(row['arrival_monotonic_s']) for row in rows]
    sizes = [int(row['bytes']) for row in rows]
    sequences = [int(row['sequence']) for row in rows]
    gaps = [(b - a) * 1000 for a, b in zip(times, times[1:])]
    if min(gaps) < 0 or any(n <= 0 or n % 4 for n in sizes):
        raise ValueError('Invalid audio timing data')
    # Unknown capture/transport offset cancels. The range measures variation
    # in arrival phase against a nominal 48kHz media clock, not A/V offset.
    consumed = 0
    phases = []
    for at, size in zip(times, sizes):
        phases.append((at - times[0] - consumed / 192000) * 1000)
        consumed += size
    return {
        'packets': len(rows),
        'sequence_discontinuities': sum(b != (a + 1) % 2**32 for a, b in zip(sequences, sequences[1:])),
        'arrival_span_s': times[-1] - times[0],
        'pcm_duration_s': sum(sizes) / 192000,
        'packet_duration_max_ms': max(sizes) / 192,
        'arrival_gap_ms': {name: percentile(gaps, q) for name, q in [('p50', .5), ('p95', .95), ('p99', .99), ('max', 1)]},
        'gaps_over_50ms': sum(gap > 50 for gap in gaps),
        'arrival_phase_range_ms': max(phases) - min(phases),
        'arrival_phase_end_change_ms': phases[-1] - phases[0],
        'note': 'USB packet completion cadence only; not console capture, AV offset or end-to-end latency.',
    }

if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('usage: analyze_pcm_timing.py audio.csv')
    print(json.dumps(analyze(sys.argv[1]), indent=2))
