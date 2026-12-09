#!/usr/bin/env python3
"""Run deployment in a private tree with fake packages, build tools and systemd."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]


class Installer(unittest.TestCase):
    def run_case(self, update=True, fail=False):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name in ('etc/default', 'etc/systemd/system', 'etc/modules-load.d',
                         'opt/sysdvr-dock-2.0.0/bin', 'usr/local/bin', 'boot/firmware',
                         'proc/device-tree', 'mock', 'build/dock'):
                (root/name).mkdir(parents=True)
            (root/'proc/device-tree/model').write_text('Raspberry Pi Zero 2 W Rev 1.0\0')
            (root/'proc/cmdline').write_text('root=/dev/mmcblk0p2')
            (root/'etc/rpi-issue').touch()
            config=root/'boot/firmware/config.txt'
            config.write_text('[all]\narm_64bit=1\n')
            original=config.read_text()
            if update:(root/'etc/sysdvr-rpi-zero-2w').write_text('/old/source\n')
            prefix=root/'opt/sysdvr-dock-2.0.0'
            for name in ('frame-tap-video', 'dock-waiting'):
                (prefix/'bin'/name).write_text('old '+name)
                (root/'build/dock'/name).write_text('new '+name)
            (root/'usr/local/bin/sysdvr-lite').write_text('old legacy')
            (root/'build/sysdvr-lite').write_text('new legacy')
            (prefix/'VERSION').write_text('old version')
            (root/'etc/default/sysdvr-lite').write_text('SYSDVR_LANGUAGE=ru\nOTHER=keep\n')
            scripts={
                'id':'echo 0', 'uname':'echo aarch64', 'findmnt':'echo ext4',
                'dpkg-query':'printf installed', 'cmake':':', 'ctest':':', 'sleep':':',
                'systemctl': 'echo "$*" >> "$TEST_ROOT/calls"\n'
                    'if [ "$1" = is-enabled ]; then echo enabled; exit 0; fi\n'
                    'if [ "$1" = enable ] && [ "$2" = sysdvr-dock.service ] && [ -f "$TEST_ROOT/fail" ]; then exit 1; fi\nexit 0',
            }
            for name,body in scripts.items():
                path=root/'mock'/name; path.write_text('#!/bin/sh\n'+body+'\n'); path.chmod(0o755)
            script=(HERE/'install.sh').read_text()
            script=script.replace('HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)', 'HERE='+str(REPO))
            script=script.replace('BUILD="$HERE/build/rpi-zero-2w"', 'BUILD='+str(root/'build'))
            for path in ('/etc/', '/opt/', '/usr/local/', '/boot/', '/proc/'):
                script=script.replace(path, str(root)+path)
            runner=root/'install.sh'; runner.write_text(script)
            if fail:(root/'fail').touch()
            result=subprocess.run(['bash',str(runner),'--offline'], text=True, capture_output=True,
                env=dict(os.environ, TEST_ROOT=str(root), PATH=str(root/'mock')+':'+os.environ['PATH']))
            self.assertEqual(result.returncode != 0, fail, result.stdout+result.stderr)
            self.assertEqual((prefix/'VERSION').read_text(), 'old version' if fail else '2.1.0-rpi-experimental\n')
            self.assertEqual((root/'usr/local/bin/sysdvr-lite').read_text(), 'old legacy' if fail else 'new legacy')
            for name in ('frame-tap-video','dock-waiting'):
                self.assertEqual((prefix/'bin'/name).read_text(), ('old ' if fail else 'new ')+name)
            self.assertIn('OTHER=keep',(root/'etc/default/sysdvr-lite').read_text())
            if update or fail:self.assertEqual(config.read_text(),original)
            else:self.assertIn('dtoverlay=dwc2,dr_mode=host',config.read_text())
            return result

    def test_first_install(self): self.run_case(update=False)
    def test_update_preserves_boot(self): self.run_case()
    def test_failed_update_rolls_back(self): self.run_case(fail=True)
    def test_failed_first_install_restores_boot(self): self.run_case(update=False,fail=True)


if __name__ == '__main__': unittest.main()
