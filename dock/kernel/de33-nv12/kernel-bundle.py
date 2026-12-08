#!/usr/bin/env python3
"""Create/verify an exact exp3 kernel bundle. Never install or extract it at /."""
import argparse
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import tarfile

VERSION = '6.18.57-nv12-exp3'
IMAGE_SHA = '4e674198f95a979c3b5d4858ed0955b68e9977f1c9059fd50d9cfd905d71b6f8'
MAX_SIZE = 256 * 1024 * 1024


def digest(data):
    return hashlib.sha256(data).hexdigest()


def allowed(name):
    path = PurePosixPath(name)
    if path.is_absolute() or '..' in path.parts or str(path) != name:
        return False
    return name in ('manifest.json', 'Image', 'config', 'System.map') or (
        name.startswith('modules/' + VERSION + '/') and len(path.parts) > 2)


def verify(bundle):
    files = {}
    total = 0
    with tarfile.open(bundle, 'r:gz') as archive:
        for entry in archive:
            if not entry.isfile() or not allowed(entry.name) or entry.name in files:
                raise ValueError('Unexpected, duplicate or unsafe member: ' + entry.name)
            total += entry.size
            if total > MAX_SIZE:
                raise ValueError('Bundle too large')
            files[entry.name] = archive.extractfile(entry).read()
    manifest = json.loads(files.pop('manifest.json'))
    if manifest.get('kernel') != VERSION or manifest.get('board') != 'Orange Pi Zero 2W':
        raise ValueError('Wrong kernel or board')
    if manifest.get('sha256') != {name: digest(data) for name, data in files.items()}:
        raise ValueError('File manifest mismatch')
    if digest(files['Image']) != IMAGE_SHA:
        raise ValueError('Unrecognized exp3 Image')
    if not any(name.endswith('.ko') for name in files):
        raise ValueError('Missing kernel modules')
    return manifest


def pack(source, module_root, output):
    if output.exists():
        raise ValueError('Output already exists')
    modules = module_root / VERSION
    if not modules.is_dir() or modules.is_symlink():
        raise ValueError('Expected versioned module directory')
    files = {'Image': (source / 'arch/arm64/boot/Image').read_bytes(),
             'config': (source / '.config').read_bytes(),
             'System.map': (source / 'System.map').read_bytes()}
    if digest(files['Image']) != IMAGE_SHA:
        raise ValueError('Image does not match validated exp3')
    for path in sorted(modules.rglob('*')):
        if path.is_symlink():
            if path.parent == modules and path.name in ('build', 'source'):
                continue  # Build-machine paths have no place on users' boards.
            raise ValueError('Unexpected module symlink: ' + str(path))
        if path.is_file():
            files['modules/' + VERSION + '/' + path.relative_to(modules).as_posix()] = path.read_bytes()
    manifest = {'kernel': VERSION, 'board': 'Orange Pi Zero 2W',
                'sha256': {name: digest(data) for name, data in files.items()},
                'installation': 'Staging bundle only. No initramfs, DTB, firmware or automatic boot activation.'}
    files['manifest.json'] = (json.dumps(manifest, indent=2) + '\n').encode()
    try:
        with tarfile.open(output, 'w:gz') as archive:
            for name, data in sorted(files.items()):
                entry = tarfile.TarInfo(name)
                entry.size, entry.mode, entry.mtime = len(data), 0o644, 0
                archive.addfile(entry, io.BytesIO(data))
        verify(output)
    except Exception:
        output.unlink(missing_ok=True)
        raise
    output.with_name(output.name + '.sha256').write_text(
        digest(output.read_bytes()) + '  ' + output.name + '\n')
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    packing = commands.add_parser('pack')
    packing.add_argument('prepared_source', type=Path)
    packing.add_argument('module_root', type=Path)
    packing.add_argument('output', type=Path)
    checking = commands.add_parser('verify')
    checking.add_argument('bundle', type=Path)
    args = parser.parse_args()
    try:
        manifest = (pack(args.prepared_source, args.module_root, args.output)
                    if args.command == 'pack' else verify(args.bundle))
    except (ValueError, OSError, KeyError, tarfile.TarError) as error:
        parser.exit(1, str(error) + '\n')
    print('Verified ' + manifest['kernel'] + ': ' + str(len(manifest['sha256'])) + ' regular files; nothing installed.')
