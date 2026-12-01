#!/usr/bin/env python3
"""Compare original PCM packets with the 8192-byte resumption tail."""
import argparse
from array import array
import json
import struct
import sys
from pathlib import Path

def energy(data):
    samples = array('h', data)
    if sys.byteorder != 'little':
        samples.byteswap()
    return sum(n*n for n in samples), max((abs(n) for n in samples), default=0)

def analyze(path):
    counts = {'video': 0, 'audio': 0, 'status': 0, 'hello': 0}
    large = []
    audio_bytes = 0
    with Path(path).open('rb') as source:
        while True:
            raw = source.read(32)
            if not raw:
                break
            if len(raw) != 32:
                raise ValueError('Truncated header')
            magic, version, flags, width, height, age, size, crop, sequence = struct.unpack('<4sHH6I', raw)
            if magic != b'SFTR' or version != 2 or size > 4*1024*1024:
                raise ValueError('Invalid SFTR header')
            data = source.read(size)
            if len(data) != size:
                raise ValueError('Truncated payload')
            if not size:
                counts['hello'] += 1
            elif flags & 16:
                counts['status'] += 1
            elif flags & 8:
                if width != 48000 or height != 2 or size % 4:
                    raise ValueError('Unsupported PCM')
                counts['audio'] += 1
                audio_bytes += size
                if size > 19200:
                    prefix_energy, prefix_peak = energy(data[:-8192])
                    tail_energy, tail_peak = energy(data[-8192:])
                    large.append({'sequence': sequence, 'bytes': size,
                                  'prefix_energy': prefix_energy, 'prefix_peak': prefix_peak,
                                  'tail_energy': tail_energy, 'tail_peak': tail_peak})
            elif flags & 2:
                counts['video'] += 1
            else:
                raise ValueError('Unsupported packet')
    prefix = sum(row['prefix_energy'] for row in large)
    tail = sum(row['tail_energy'] for row in large)
    return {'packets': counts, 'pcm_duration_s': audio_bytes/192000,
            'large_packets': len(large),
            'large_packets_with_nonzero_prefix_zero_tail': sum(row['prefix_peak']>0 and row['tail_peak']==0 for row in large),
            'large_packet_energy_in_discarded_prefix_fraction': prefix/(prefix+tail) if prefix+tail else None,
            'large_packet_examples': large[:12]}

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture')
    args = parser.parse_args()
    print(json.dumps(analyze(args.capture), indent=2))
