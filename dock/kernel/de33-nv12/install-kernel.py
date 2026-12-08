#!/usr/bin/env python3
"""Opt-in kernel installation for the validated Armbian Orange Pi Zero 2W only.
No reboot is automatic during installation. A boot watchdog needs userspace;
it cannot recover a kernel that fails before systemd (microSD recovery required).
"""
import argparse
import fcntl
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

HERE = Path(__file__).resolve().parent
STATE = Path('/var/lib/sysdvr-kernel')
BOOT = Path('/boot')
VERSION = '6.18.57-nv12-exp3'
STOCK = '6.18.57-current-sunxi64'

def run(*args):
    subprocess.run(args, check=True)

def atomic(path, data, mode=0o644):
    temp = path.with_name(path.name + '.sysdvr-new')
    temp.write_bytes(data)
    temp.chmod(mode)
    os.replace(temp, path)

def link(path, target):
    temp = path.with_name(path.name + '.sysdvr-new')
    temp.unlink(missing_ok=True)
    temp.symlink_to(target)
    os.replace(temp, path)

def preflight():
    if os.geteuid():
        raise ValueError('Run as root')
    if os.uname().machine != 'aarch64':
        raise ValueError('ARM64 required')
    if b'xunlong,orangepi-zero2w' not in Path('/proc/device-tree/compatible').read_bytes().split(b'\0'):
        raise ValueError('Only Orange Pi Zero 2W is validated')
    release = Path('/etc/armbian-release').read_text()
    if 'BOARD=orangepizero2w\n' not in release or 'LINUXFAMILY=sunxi64\n' not in release:
        raise ValueError('Unsupported Armbian board/family')
    if os.uname().release not in (STOCK, VERSION):
        raise ValueError('Untested running kernel baseline')
    if (BOOT / 'dtb').resolve() != (BOOT / ('dtb-' + STOCK)).resolve():
        raise ValueError('Expected validated stock DTB selection')
    if not Path('/lib').is_symlink() or Path('/lib').resolve() != Path('/usr/lib'):
        raise ValueError('Expected /lib -> usr/lib; refusing to change it')
    for name in ('Image', 'uInitrd'):
        if not (BOOT / name).is_symlink() or not (BOOT / name).is_file():
            raise ValueError('Expected existing boot symlink: ' + name)
    for name in ('vmlinuz-' + STOCK, 'uInitrd-' + STOCK, 'dtb-' + STOCK):
        if not (BOOT / name).exists():
            raise ValueError('Missing preserved stock boot file: ' + name)
    for tool in ('mkinitramfs', 'mkimage', 'depmod', 'systemctl'):
        if not shutil.which(tool):
            raise ValueError('Missing tool: ' + tool)
    if shutil.disk_usage(BOOT).free < 160 * 1024 * 1024:
        raise ValueError('Need at least 160 MiB free on /boot')

def rollback():
    meta = json.loads((STATE / 'previous.json').read_text())
    for name in ('Image', 'uInitrd'):
        if not (BOOT / meta[name]).is_file():
            raise ValueError('Previous boot target missing: ' + meta[name])
    atomic(BOOT / 'armbianEnv.txt', (STATE / 'armbianEnv.txt').read_bytes())
    for name in ('Image', 'uInitrd'):
        target = meta[name]
        if not (BOOT / target).is_file():
            raise ValueError('Previous boot target missing: ' + target)
        link(BOOT / name, target)
    (STATE / 'pending').unlink(missing_ok=True)
    run('systemctl', 'disable', '--now', 'sysdvr-kernel-rollback.timer')
    os.sync()
    print('Previous boot selection restored. Reboot to use it; versioned files retained.')

def stage_boot_files(stage):
    # A reinstall must not overwrite the initramfs referenced by the saved
    # links. Keep each generated initramfs under a content-versioned name.
    generation = VERSION + '-sysdvr-' + hashlib.sha256((stage / 'initrd').read_bytes() + (stage / 'uInitrd').read_bytes()).hexdigest()[:16]
    for name, source in (('vmlinuz-', 'Image'), ('config-', 'config'), ('System.map-', 'System.map')):
        target = BOOT / (name + VERSION)
        data = (stage / source).read_bytes()
        if target.exists():
            if target.read_bytes() != data:
                raise ValueError('Conflicting versioned boot file: ' + str(target))
        else:
            atomic(target, data)
    for name, source in (('initrd.img-', 'initrd'), ('uInitrd-', 'uInitrd')):
        atomic(BOOT / (name + generation), (stage / source).read_bytes())
    return generation


def install(bundle):
    preflight()
    if (STATE / 'pending').exists():
        raise ValueError('Previous trial pending: confirm or rollback first')
    spec = importlib.util.spec_from_file_location('bundle', HERE / 'kernel-bundle.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    manifest = module.verify(bundle)  # Validate the entire archive BEFORE writes.
    with tempfile.TemporaryDirectory(prefix='sysdvr-kernel-') as temp:
        stage = Path(temp)
        with tarfile.open(bundle, 'r:gz') as archive:
            for entry in archive:
                path = stage / entry.name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(archive.extractfile(entry).read())
        destination = Path('/usr/lib/modules') / VERSION
        if destination.exists():
            # Never overwrite another build carrying the same kernel release.
            for name, digest in manifest['sha256'].items():
                if name.startswith('modules/'):
                    existing = Path('/usr/lib') / name
                    if not existing.is_file() or hashlib.sha256(existing.read_bytes()).hexdigest() != digest:
                        raise ValueError('Installed module differs: ' + name)
        else:
            with tempfile.TemporaryDirectory(prefix='.sysdvr-modules-', dir='/usr/lib/modules') as module_temp:
                staged_modules = Path(module_temp) / VERSION
                shutil.copytree(stage / 'modules' / VERSION, staged_modules)
                os.replace(staged_modules, destination)
        image = BOOT / ('vmlinuz-' + VERSION)
        if image.exists() and hashlib.sha256(image.read_bytes()).hexdigest() != module.IMAGE_SHA:
            raise ValueError('Existing versioned Image differs')
        run('depmod', '-a', VERSION)
        run('mkinitramfs', '-o', str(stage / 'initrd'), VERSION)
        run('mkimage', '-A', 'arm64', '-O', 'linux', '-T', 'ramdisk', '-C', 'gzip',
            '-n', 'sysdvr ' + VERSION, '-d', str(stage / 'initrd'), str(stage / 'uInitrd'))
        # Back up the actual boot selection, not an assumed stock selection.
        STATE.mkdir(parents=True, exist_ok=True)
        atomic(STATE / 'armbianEnv.txt', (BOOT / 'armbianEnv.txt').read_bytes())
        atomic(STATE / 'previous.json', json.dumps({n: os.readlink(BOOT / n) for n in ('Image', 'uInitrd')}).encode())
        shutil.copy2(__file__, STATE / 'install-kernel.py')
        generation = stage_boot_files(stage)
        unit = '[Unit]\nDescription=Restore unconfirmed SysDVR kernel boot selection\nConditionPathExists=/var/lib/sysdvr-kernel/pending\n[Service]\nType=oneshot\nExecStart=/usr/bin/python3 /var/lib/sysdvr-kernel/install-kernel.py rollback --reboot\n'
        timer = '[Unit]\nDescription=Revert unconfirmed SysDVR kernel after userspace boots\nConditionPathExists=/var/lib/sysdvr-kernel/pending\n[Timer]\nOnBootSec=300s\nUnit=sysdvr-kernel-rollback.service\n[Install]\nWantedBy=timers.target\n'
        atomic(Path('/etc/systemd/system/sysdvr-kernel-rollback.service'), unit.encode())
        atomic(Path('/etc/systemd/system/sysdvr-kernel-rollback.timer'), timer.encode())
        run('systemctl', 'daemon-reload')
        run('systemctl', 'enable', 'sysdvr-kernel-rollback.timer') # Next boot only.
        env = (BOOT / 'armbianEnv.txt').read_text().splitlines()
        found = False
        for i, line in enumerate(env):
            if line.startswith('extraargs='):
                args = [x for x in line[len('extraargs='):].split() if not x.startswith('sun50i_planes.experimental_nv12=')]
                env[i] = 'extraargs=' + ' '.join(args + ['sun50i_planes.experimental_nv12=1'])
                found = True
        if not found:
            env.append('extraargs=sun50i_planes.experimental_nv12=1')
        atomic(STATE / 'pending', Path('/proc/sys/kernel/random/boot_id').read_bytes())
        try:
            atomic(BOOT / 'armbianEnv.txt', ('\n'.join(env) + '\n').encode())
            link(BOOT / 'Image', 'vmlinuz-' + VERSION)
            link(BOOT / 'uInitrd', 'uInitrd-' + generation)
            os.sync()
        except BaseException:
            rollback()
            raise
    print('Installed and selected ' + VERSION + '. Reboot manually, verify, then run confirm within five minutes of boot.')
    print('Watchdog requires systemd. A pre-userspace boot failure requires physical microSD recovery.')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=('install', 'rollback', 'confirm'))
    parser.add_argument('bundle', nargs='?', type=Path)
    parser.add_argument('--reboot', action='store_true')
    args = parser.parse_args()
    try:
        if os.geteuid():
            raise ValueError('Run as root')
        lock = open('/run/lock/sysdvr-kernel.lock', 'w')
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if args.command == 'install':
            if not args.bundle:
                raise ValueError('Bundle required')
            install(args.bundle)
        elif args.command == 'rollback':
            rollback()
        else:
            if os.uname().release != VERSION:
                raise ValueError('Expected running ' + VERSION)
            if (STATE / 'pending').exists() and (STATE / 'pending').read_bytes() == Path('/proc/sys/kernel/random/boot_id').read_bytes():
                raise ValueError('Reboot into the selected kernel before confirmation')
            (STATE / 'pending').unlink(missing_ok=True)
            run('systemctl', 'disable', '--now', 'sysdvr-kernel-rollback.timer')
            os.sync()
            print('Kernel confirmed; boot rollback disarmed.')
        if args.reboot:
            run('systemctl', '--no-block', 'reboot')
    except (ValueError, OSError, subprocess.CalledProcessError, tarfile.TarError) as error:
        parser.exit(1, str(error) + '\n')
