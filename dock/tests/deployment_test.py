#!/usr/bin/env python3
"""Exercise deployment success/rollback in a private filesystem with fake systemd."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

DOCK = Path(__file__).parents[1]


class Deployment(unittest.TestCase):
    def run_case(self, fail, mode="gpu"):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name in ('opt', 'usr/local/bin', 'etc/systemd/system', 'etc/default', 'mock', 'build'):
                (root / name).mkdir(parents=True)
            prefix = root / 'opt/sysdvr-dock-2.0.0'
            (prefix / 'bin').mkdir(parents=True)
            for name in ('frame-tap-video', 'dock-waiting'):
                for base, data in ((root/'build', 'new'), (prefix/'bin', 'old')):
                    p=base/name;p.write_text(data);p.chmod(0o755)
            (root/'usr/local/bin/sysdvr-lite').touch(mode=0o755)
            config=root/'etc/default/sysdvr-dock'
            config.write_text('OTHER=keep\nSFT_DIRECT_NV12=1\n')
            (prefix/'source_manager.py').write_text('old manager')
            (prefix/'VERSION').write_text('old version')
            for name in DOCK.joinpath('systemd').glob('*.service'):
                (root/'etc/systemd/system'/name.name).write_text('old unit')
            scripts={
                'id': '#!/bin/sh\necho 0\n',
                'systemd-analyze': '#!/bin/sh\nexit 0\n',
                'sleep': '#!/bin/sh\nexit 0\n',
                'systemctl': '#!/bin/sh\necho "$*" >> "$SYSDVR_DEPLOY_ROOT/calls"\n'
                             'if [ "$1" = restart ] && [ -f "$SYSDVR_DEPLOY_ROOT/fail" ]; then exit 1; fi\nexit 0\n'}
            for name, data in scripts.items():
                path=root/'mock'/name;path.write_text(data);path.chmod(0o755)
            if fail:(root/'fail').touch()
            env=dict(os.environ, SYSDVR_DEPLOY_ROOT=str(root), PATH=str(root/'mock')+':'+os.environ['PATH'])
            result=subprocess.run(['sh',str(DOCK/'deploy.sh'),str(root/'build'),mode],env=env,capture_output=True,text=True)
            self.assertEqual(result.returncode != 0, fail, result.stdout+result.stderr)
            self.assertEqual((prefix/'bin/frame-tap-video').read_text(), 'old' if fail else 'new')
            self.assertIn('OTHER=keep',config.read_text())
            self.assertIn('SFT_DIRECT_NV12='+('1' if fail or mode=='preserve' else '0'),config.read_text())
            if fail:
                self.assertEqual((prefix/'source_manager.py').read_text(),'old manager')
                self.assertEqual((prefix/'VERSION').read_text(),'old version')
                self.assertEqual((root/'etc/systemd/system/sysdvr-dock.service').read_text(),'old unit')
                self.assertIn('start sysdvr-dock.service',(root/'calls').read_text())

    def test_success(self):self.run_case(False)
    def test_preserve_retains_nv12(self):self.run_case(False,"preserve")
    def test_failed_restart_restores_files(self):self.run_case(True)


if __name__ == '__main__':unittest.main()
