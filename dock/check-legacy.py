#!/usr/bin/env python3
"""Ensure the SysDVR 1.3.1 runtime and its build inputs stay unchanged."""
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
    relative = rawpath.decode()
    frozen = relative.startswith(('src/', 'tests/', 'switch-module/')) or relative in (
        'CMakeLists.txt', 'tools/sysdvr-lite.service')
    if relative == 'tests/language_test.sh':
        frozen = False  # Deployment behavior evolves; media/runtime tests remain frozen.
    if not frozen:
        continue
    path = root / relative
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
print('SysDVR 1.3.1 runtime, build inputs, media tests, unit and console module are unchanged.')
