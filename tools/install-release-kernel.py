#!/usr/bin/env python3
"""Download the pinned, tested kernel; delegate all boot changes to its installer."""
import argparse
import hashlib
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import urllib.request

KERNEL_DIR = Path(__file__).resolve().parents[1] / 'dock/kernel/de33-nv12'
URL = ('https://github.com/VLPLAY-Games/sysdvr-lite/releases/download/v2.1.0/'
       'sysdvr-lite-opi-zero2w-nv12-kernel-6.18.57-exp3.tar.gz')
SHA256 = 'c01ea33bf8dad00f77d836baf49b03c2febcaa6b3e9ae067ba96d67a52e76786'
MAX_DOWNLOAD = 256 * 1024 * 1024


def download(destination):
    digest = hashlib.sha256()
    total = 0
    with urllib.request.urlopen(URL, timeout=60) as response, destination.open('wb') as output:
        while chunk := response.read(1024 * 1024):
            total += len(chunk)
            if total > MAX_DOWNLOAD:
                raise ValueError('Kernel download exceeds size limit')
            digest.update(chunk)
            output.write(chunk)
    if digest.hexdigest() != SHA256:
        raise ValueError('Kernel archive SHA256 mismatch; no boot files changed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle', nargs='?', type=Path, help='use a local bundle instead of downloading')
    parser.add_argument('--check', action='store_true', help='check platform only; do not download or install')
    args = parser.parse_args()
    spec = importlib.util.spec_from_file_location('kernel_install', KERNEL_DIR / 'install-kernel.py')
    installer = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(installer)
    # Check the actual board/baseline before spending bandwidth. install-kernel
    # repeats this under its lock and validates archive members before writes.
    installer.preflight()
    if (installer.STATE / 'pending').exists():
        raise ValueError('Previous kernel trial pending: confirm or rollback first')
    if args.check:
        return
    with tempfile.TemporaryDirectory(prefix='sysdvr-kernel-') as directory:
        bundle = args.bundle
        if bundle is None:
            bundle = Path(directory) / 'kernel.tar.gz'
            print('Downloading validated exp3 kernel: ' + URL, flush=True)
            download(bundle)
        # Keep locking and pending-trial handling in the original CLI.
        subprocess.run([sys.executable, str(KERNEL_DIR / 'install-kernel.py'),
                        'install', str(bundle.resolve())], check=True)


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
