#!/usr/bin/env python3
"""Host-only checks; these do not emulate the video hardware."""
import tempfile
import unittest
from pathlib import Path
from prepare_boot import render, BEGIN, END
from detect_devices import detect


class Configuration(unittest.TestCase):
    def test_boot_edit_preserves_unrelated_sections_and_is_idempotent(self):
        old = '[all]\narm_64bit=1\ndtoverlay=vc4-kms-v3d\n[pi4]\ngpu_mem=64\n# keep\n'
        new = render(old)
        self.assertIn('arm_64bit=1', new)
        self.assertIn('[pi4]', new)
        self.assertIn('# keep', new)
        active = [line for line in new.splitlines() if not line.startswith('#')]
        self.assertEqual(active.count('dtoverlay=vc4-kms-v3d,cma-128'), 1)
        self.assertNotIn('gpu_mem=64', active)
        self.assertTrue(new.index('[all]', new.index(BEGIN)) < new.index('gpu_mem=128'))
        self.assertEqual(render(new), new)
        self.assertEqual(new.count(END), 1)

    def test_bad_managed_block_rejected(self):
        with self.assertRaises(ValueError):
            render(BEGIN + '\nmissing end\n')

    def test_card1_hdmi_with_simpledrm_card0_and_alsa_card2(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name, state in [('card0-HDMI-A-1', 'disconnected'), ('card1-HDMI-A-1', 'connected')]:
                connector = root / 'sys/class/drm' / name
                connector.mkdir(parents=True)
                (connector / 'status').write_text(state)
            for number, identifier in [(0, 'Headphones'), (2, 'vc4hdmi')]:
                card = root / 'proc/asound' / f'card{number}'
                card.mkdir(parents=True)
                (card / 'id').write_text(identifier)
            self.assertEqual(detect(root / 'sys', root / 'proc'),
                             ('/dev/dri/card1', 'plughw:CARD=vc4hdmi,DEV=0'))

    def test_disconnected_hdmi_still_selects_kms_without_playback(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            connector = root / 'sys/class/drm/card1-HDMI-A-1'
            connector.mkdir(parents=True)
            (connector / 'status').write_text('disconnected')
            self.assertEqual(detect(root / 'sys', root / 'proc'), ('/dev/dri/card1', None))


if __name__ == '__main__':
    unittest.main()
