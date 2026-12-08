#!/usr/bin/env python3
"""Boot rollback is tested in a private filesystem, never against host /boot."""
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('installer', Path(__file__).parents[1] / 'kernel/de33-nv12/install-kernel.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

class Rollback(unittest.TestCase):
    def test_reinstall_preserves_old_initramfs(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);boot=root/'boot';stage=root/'stage'
            boot.mkdir();stage.mkdir()
            old=boot/('uInitrd-'+m.VERSION);old.write_bytes(b'old initramfs')
            for name in ('Image','config','System.map','initrd','uInitrd'):
                (stage/name).write_bytes(('new '+name).encode())
            with patch.object(m,'BOOT',boot):
                generation=m.stage_boot_files(stage)
                self.assertEqual(old.read_bytes(),b'old initramfs')
                self.assertEqual((boot/('uInitrd-'+generation)).read_bytes(),b'new uInitrd')
                self.assertEqual(generation,m.stage_boot_files(stage))
                (stage/'config').write_bytes(b'conflicting config')
                with self.assertRaises(ValueError):m.stage_boot_files(stage)

    def test_restore_and_missing_target(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            boot, state = root / 'boot', root / 'state'
            boot.mkdir(); state.mkdir()
            (state / 'previous.json').write_text('{"Image":"old-image","uInitrd":"old-initrd"}')
            (state / 'armbianEnv.txt').write_text('original\n')
            (boot / 'armbianEnv.txt').write_text('new\n')
            (boot / 'old-image').write_text('image')
            (boot / 'Image').symlink_to('old-image')
            (state / 'pending').write_text('pending')
            with patch.object(m, 'STATE', state), patch.object(m, 'BOOT', boot), patch.object(m, 'run') as run, patch.object(m.os, 'sync'):
                with self.assertRaises(ValueError): m.rollback()
                self.assertEqual((boot / 'armbianEnv.txt').read_text(), 'new\n')
                self.assertTrue((state / 'pending').exists())
                (boot / 'old-initrd').write_text('initrd')
                m.rollback()
                self.assertEqual((boot / 'armbianEnv.txt').read_text(), 'original\n')
                self.assertEqual((boot / 'uInitrd').readlink(), Path('old-initrd'))
                self.assertFalse((state / 'pending').exists())
                run.assert_called_once_with('systemctl', 'disable', '--now', 'sysdvr-kernel-rollback.timer')

if __name__ == '__main__': unittest.main()
