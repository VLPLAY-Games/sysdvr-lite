#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import tempfile
import unittest
spec=importlib.util.spec_from_file_location('trace',Path(__file__).parents[2]/'tools/analyze-frame-trace.py')
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
class Trace(unittest.TestCase):
    def test_regular_arrivals_straddling_refresh(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'trace.csv'
            path.write_text('0,6000000,16666667\n33333333,39333333,66666667\n66666667,72666667,83333333\n')
            result=m.summarize(path)
            self.assertEqual(result['display_gaps_over_42ms'],1)
            self.assertEqual(result['long_50ms_with_adjacent_short_and_regular_arrival'],1)
            self.assertAlmostEqual(result['work_ms']['avg'],6)
    def test_incomplete(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'trace.csv';path.write_text('1,2,3\n')
            with self.assertRaises(ValueError):m.summarize(path)
if __name__=='__main__':unittest.main()
