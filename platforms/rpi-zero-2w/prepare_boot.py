#!/usr/bin/env python3
"""Prepare config.txt only; never write hardware sysfs or apply a live modeset."""
import argparse
from pathlib import Path
import re
import shutil

BEGIN = '# BEGIN sysdvr-lite Raspberry Pi Zero 2 W'
END = '# END sysdvr-lite Raspberry Pi Zero 2 W'
BLOCK = f'''{BEGIN}
[all]
# Experimental starting budget, to be checked under 1080p30 load.
gpu_mem=128
dtoverlay=vc4-kms-v3d,cma-128
dtoverlay=dwc2,dr_mode=host
{END}
'''


def render(text):
    if text.count(BEGIN) != text.count(END) or text.count(BEGIN) > 1:
        raise ValueError('malformed managed boot block')
    text = re.sub(re.escape(BEGIN) + r'.*?' + re.escape(END) + r'\n?', '', text, flags=re.S)
    lines = []
    for line in text.splitlines():
        # A known Zero 2 W is the only target; preserve other settings/comments.
        if re.match(r'\s*(gpu_mem(?:_256|_512|_1024)?\s*=|dtoverlay\s*=\s*(?:vc4-(?:f?kms)-v3d|dwc2)(?:,|\s*$))', line):
            lines.append('# superseded by sysdvr-lite: ' + line)
        else:
            lines.append(line)
    return '\n'.join(lines).rstrip() + '\n\n' + BLOCK


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('config', type=Path)
    parser.add_argument('--write', action='store_true')
    args = parser.parse_args()
    original = args.config.read_text()
    updated = render(original)
    if not args.write:
        print(updated, end='')
        return
    if updated == original:
        return
    backup = args.config.with_name(args.config.name + '.before-sysdvr-rpi')
    if not backup.exists():
        shutil.copy2(args.config, backup)
    # Preserve the existing file's permissions and boot filesystem semantics.
    args.config.write_text(updated)


if __name__ == '__main__':
    main()
