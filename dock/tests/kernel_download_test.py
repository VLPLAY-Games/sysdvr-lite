"""No network, no boot changes: exercise the real downloader's failure gates."""
import hashlib
import importlib.util
import io
from pathlib import Path
import tempfile
import subprocess
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, patch

spec = importlib.util.spec_from_file_location('download', Path(__file__).resolve().parents[2] / 'tools/install-release-kernel.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

class DownloadTest(unittest.TestCase):
    def invoke_main(self, state, args, fetch):
        installer = SimpleNamespace(STATE=state, preflight=Mock())
        spec = SimpleNamespace(loader=SimpleNamespace(exec_module=lambda unused: None))
        with patch.object(module.importlib.util, 'spec_from_file_location', return_value=spec), \
             patch.object(module.importlib.util, 'module_from_spec', return_value=installer), \
             patch.object(module.sys, 'argv', ['install-release-kernel.py'] + args), \
             patch.object(module, 'download', fetch), \
             patch.object(module.subprocess, 'run') as run:
            try:
                module.main()
            finally:
                self.assertEqual(installer.preflight.call_count, 1)
                self.assertFalse(run.called)

    def test_preflight_only_never_downloads_or_installs(self):
        with tempfile.TemporaryDirectory() as directory:
            fetch = Mock()
            self.invoke_main(Path(directory), ['--check'], fetch)
            fetch.assert_not_called()

    def test_pending_trial_never_downloads_or_installs(self):
        with tempfile.TemporaryDirectory() as directory:
            state = Path(directory)
            (state / 'pending').write_text('unconfirmed')
            fetch = Mock()
            with self.assertRaisesRegex(ValueError, 'trial pending'):
                self.invoke_main(state, [], fetch)
            fetch.assert_not_called()

    def test_failed_download_never_runs_boot_installer(self):
        with tempfile.TemporaryDirectory() as directory:
            fetch = Mock(side_effect=ValueError('SHA256 mismatch'))
            with self.assertRaisesRegex(ValueError, 'SHA256 mismatch'):
                self.invoke_main(Path(directory), [], fetch)
            fetch.assert_called_once()
            self.assertFalse(fetch.call_args.args[0].parent.exists())

    def test_conflicting_installer_flags_fail_before_mutation(self):
        root = Path(__file__).resolve().parents[2]
        for script in ('install.sh', 'update.sh'):
            result = subprocess.run(['bash', str(root / script), '--install-kernel',
                                     '--kernel-bundle', '/not-used'],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('choose --install-kernel or --kernel-bundle', result.stderr)

    def fetch(self, data, digest, limit=1024):
        with tempfile.TemporaryDirectory() as directory:
            target = Path(directory) / 'kernel'
            with patch.object(module.urllib.request, 'urlopen', return_value=io.BytesIO(data)), patch.object(module, 'SHA256', digest), patch.object(module, 'MAX_DOWNLOAD', limit):
                module.download(target)
            return target.read_bytes()

    def test_exact_archive(self):
        data = b'known archive'
        self.assertEqual(self.fetch(data, hashlib.sha256(data).hexdigest()), data)

    def test_corruption(self):
        with self.assertRaisesRegex(ValueError, 'SHA256 mismatch'):
            self.fetch(b'corrupted', '0' * 64)

    def test_size_limit(self):
        with self.assertRaisesRegex(ValueError, 'size limit'):
            self.fetch(b'oversize', '0' * 64, 3)

    def test_network_failure(self):
        with patch.object(module.urllib.request, 'urlopen', side_effect=OSError('offline')):
            with tempfile.TemporaryDirectory() as directory:
                with self.assertRaises(OSError):
                    module.download(Path(directory) / 'kernel')

if __name__ == '__main__':
    unittest.main()
