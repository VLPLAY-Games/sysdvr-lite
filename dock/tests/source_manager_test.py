#!/usr/bin/env python3
"""Hardware discovery and exclusive handoff contract, without real systemd."""
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("source_manager", Path(__file__).parents[1] / "source_manager.py")
manager = importlib.util.module_from_spec(spec)
spec.loader.exec_module(manager)


class Sources(unittest.TestCase):
    def test_realistic_sysfs_and_unplug_during_scan(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            devices = root / "bus/usb/devices"
            for name, vid, pid in [("1-1", "1209", "5f1e"), ("2-1", "18d1", "4ee0"), ("usb1", "1d6b", "0002")]:
                path = devices / name
                path.mkdir(parents=True)
                (path / "idVendor").write_text(vid)
                (path / "idProduct").write_text(pid)
            (devices / "1-1:1.0").mkdir()  # interface, not a USB device
            (devices / "2-1/idProduct").unlink()  # device vanishes mid-scan
            self.assertEqual(manager.detect_sources(root), {"frame-tap"})
            hdmi = root / "class/drm/card0-HDMI-A-1"
            hdmi.mkdir(parents=True)
            (hdmi / "status").write_text("connected\n")
            self.assertTrue(manager.display_connected(root))
            (hdmi / "status").write_text("disconnected\n")
            self.assertFalse(manager.display_connected(root))

    def test_hdmi_loss_and_usb_protocol_switch(self):
        self.assertEqual(manager.choose_source({"frame-tap"}, False, "frame-tap"), "waiting")
        self.assertEqual(manager.choose_source(set(), True, "frame-tap"), "waiting")
        self.assertEqual(manager.choose_source({"sysdvr"}, True, "frame-tap"), "sysdvr")
        self.assertEqual(manager.choose_source({"sysdvr", "frame-tap"}, True, "frame-tap"), "frame-tap")
        self.assertEqual(manager.choose_source({"sysdvr", "frame-tap"}, True, None), "sysdvr")

    def test_transient_disconnect_is_debounced(self):
        debounce = manager.Debounce(0.75)
        self.assertFalse(debounce.ready("frame-tap", 0))
        self.assertTrue(debounce.ready("frame-tap", 1))
        self.assertFalse(debounce.ready(None, 1.1))
        self.assertFalse(debounce.ready("frame-tap", 1.2))
        self.assertTrue(debounce.ready("frame-tap", 2))

    def test_stop_failure_prevents_next_display_owner(self):
        systemd = manager.Systemd()
        calls = []
        def call(*args):
            calls.append(args)
            if args[0] == "stop":
                raise RuntimeError("stop failed")
        systemd.call = call
        with self.assertRaises(RuntimeError):
            systemd.transition("frame-tap")
        self.assertEqual(len(calls), 1)

    def test_all_workers_stop_before_next_start(self):
        systemd = manager.Systemd()
        calls = []
        systemd.call = lambda *args: calls.append(args)
        systemd.transition("sysdvr")
        self.assertEqual(set(calls[0][1:]), set(manager.UNITS.values()))
        self.assertEqual(calls[-1], ("start", "sysdvr-lite.service"))
        calls.clear()
        systemd.transition(None)
        self.assertEqual(calls, [("stop", *manager.UNITS.values())])

    def test_failed_worker_recovers_without_usb_change(self):
        class Stop:
            turns = 0
            def is_set(self):
                self.turns += 1
                return self.turns > 4
            def wait(self, _seconds):
                pass
        class Workers:
            transitions = []
            states = iter(["failed", "active"])
            def transition(self, target):
                self.transitions.append(target)
            def state(self, _source):
                return next(self.states)
            def call(self, *args):
                self.stopped = args
        workers = Workers()
        with patch.object(manager, "detect_sources", return_value={"frame-tap"}), \
             patch.object(manager, "display_connected", return_value=True), \
             patch.object(manager.time, "monotonic", side_effect=[0, 1, 12, 22]):
            manager.run(Path("/unused"), workers, Stop())
        self.assertEqual(workers.transitions, ["frame-tap", "frame-tap"])
        self.assertEqual(workers.stopped, ("stop", *manager.UNITS.values()))


class ConsoleHandoff(unittest.TestCase):
    def test_restore_original_mode_and_close_once(self):
        def ioctl(fd, request, argument):
            if request == 0x4B3B:
                argument[:] = manager.struct.pack("i", 0)
        with patch.object(manager.os, "open", return_value=42), \
             patch.object(manager.os, "close") as close, \
             patch.object(manager.fcntl, "ioctl", side_effect=ioctl) as calls:
            guard = manager.ConsoleGuard()
            guard.close()
            guard.close()
            self.assertEqual(calls.call_args_list[-2].args, (42, 0x4B3A, 1))
            self.assertEqual(calls.call_args_list[-1].args, (42, 0x4B3A, 0))
            close.assert_called_once_with(42)


class DisplayHandoff(unittest.TestCase):
    def test_keeper_drops_master_and_closes_once(self):
        with patch.object(manager.os, "open", return_value=43), \
             patch.object(manager.os, "close") as close, \
             patch.object(manager.fcntl, "ioctl") as ioctl:
            keeper = manager.DisplayLifetime()
            ioctl.assert_called_once_with(43, 0x641F, 0)
            close.assert_not_called()
            keeper.close()
            keeper.close()
            close.assert_called_once_with(43)

    def test_keeper_closes_on_drop_failure(self):
        with patch.object(manager.os, "open", return_value=43), \
             patch.object(manager.os, "close") as close, \
             patch.object(manager.fcntl, "ioctl", side_effect=OSError(manager.errno.EIO, "failed")):
            keeper = manager.DisplayLifetime()
            self.assertIsNone(keeper.fd)
            close.assert_called_once_with(43)


if __name__ == "__main__":
    unittest.main()
