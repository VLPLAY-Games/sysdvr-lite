#!/usr/bin/env python3
"""Verify the exact DRM source subset before applying the experimental patch."""
import hashlib,json,pathlib,subprocess,sys
here=pathlib.Path(__file__).resolve().parent
if len(sys.argv)!=2:
    raise SystemExit('Usage: check-base.py /path/to/prepared-linux-source')
root=pathlib.Path(sys.argv[1]).resolve()
for name,hashes in json.loads((here/'source-hashes.json').read_text()).items():
    f=root/name
    if not f.is_file() or hashlib.sha256(f.read_bytes()).hexdigest()!=hashes['before']:
        raise SystemExit('Unsupported source baseline: '+name)
subprocess.run(['patch','--dry-run','--batch','--fuzz=0','-p1','-i',str(here/'0001-experimental-nv12.patch')],cwd=root,check=True)
print('Exact source baseline and patch dry-run verified; nothing installed.')
