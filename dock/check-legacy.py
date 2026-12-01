#!/usr/bin/env python3
"""Ensure every v1.3.1 tracked file retains its exact content and mode."""
import hashlib
from pathlib import Path
import subprocess
import sys
root = Path(__file__).resolve().parents[1]
entries = subprocess.check_output(['git', 'ls-tree', '-rz', 'v1.3.1'], cwd=root).split(b'\0')
errors = []
for entry in entries:
    if not entry:
        continue
    meta, rawpath = entry.split(b'\t', 1)
    mode, kind, oid = meta.split()
    path = root / rawpath.decode()
    if kind != b'blob':
        errors.append(f'unsupported entry: {path}')
        continue
    if not path.is_file():
        errors.append(f'missing: {path}')
        continue
    data = path.read_bytes()
    actual = hashlib.sha1(b'blob ' + str(len(data)).encode() + b'\0' + data).hexdigest().encode()
    if actual != oid or bool(path.stat().st_mode & 0o111) != (mode == b'100755'):
        errors.append(f'changed: {path}')
if errors:
    print('\n'.join(errors), file=sys.stderr)
    sys.exit(1)
print('Every tracked v1.3.1 file is unchanged (content and executable mode).')
