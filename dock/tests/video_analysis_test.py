#!/usr/bin/env python3
"""Check that interrupted logs and distinct A/B phases aren't misreported."""
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    'video_analysis', Path(__file__).parents[2] / 'tools/analyze-video-run.py')
analysis = importlib.util.module_from_spec(spec)
spec.loader.exec_module(analysis)


class Analysis(unittest.TestCase):
    def test_incomplete_run_is_not_a_pass(self):
        result = analysis.summarize('diagnostic video mode: NV12\n')
        self.assertFalse(result['session_finished'])
        self.assertFalse(result['session_error_counters_zero'])
        self.assertIsNone(result['phases'][0]['work_avg_ms'])

    def test_exit_without_audio_counters_is_not_a_pass(self):
        result = analysis.summarize('diagnostic exit: signal=15 sender=1 rc=0\n')
        self.assertTrue(result['session_finished'])
        self.assertFalse(result['session_error_counters_zero'])

    def test_modes_do_not_merge_and_error_is_retained(self):
        result = analysis.summarize('''diagnostic video mode: GPU
video work ms: arrival -> HDMI submission avg 13.0 p95 14.0
diagnostic video mode: NV12
video work ms: arrival -> HDMI submission avg 6.0 p95 7.0
video input cadence: max_interval_ms=45.0 gaps_over_42ms=1/300 queue_before_decode_max_ms=2.0
diagnostic video mode: GPU
video work ms: arrival -> HDMI submission avg 12.0 p95 13.0
audio: underruns=1 write_errors=0
diagnostic exit: signal=15 sender=1 rc=0
shown=900 received_audio=900 failed=0
''')
        self.assertEqual([p['mode'] for p in result['phases']], ['GPU', 'NV12', 'GPU'])
        self.assertEqual([p['work_avg_ms'] for p in result['phases']], [13, 6, 12])
        self.assertEqual(result['phases'][1]['input_gaps_over_42ms'], 1)
        self.assertTrue(result['session_finished'])
        self.assertFalse(result['session_error_counters_zero'])


if __name__ == '__main__':
    unittest.main()
