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
            self.assertEqual(result['long_interval_boundary_groups']['refresh_boundary_with_arrival_and_submission_at_most_42ms'],1)
            gap=result['long_intervals'][0]
            self.assertAlmostEqual(gap['display_ms'],gap['arrival_ms']+gap['work_delta_ms']+gap['vblank_wait_delta_ms'])
    def test_long_interval_boundaries(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'trace.csv'
            # First gap is already late at USB arrival; second becomes late
            # between arrival and submission (work rises from 6 to 16 ms).
            path.write_text('0,6000000,16000000\n50000000,56000000,66000000\n83333333,99333333,116000000\n')
            result=m.summarize(path)
            groups=result['long_interval_boundary_groups']
            self.assertEqual(groups['arrival_over_42ms'],1)
            self.assertEqual(groups['submission_over_42ms_with_regular_arrival'],1)
            self.assertEqual(sum(groups.values()),2)
    def test_stage_trace(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'trace.csv'
            # USB tail=2ms, parser=.1, enqueue=.1, queue=.3, prepare=.5,
            # decode=3, render=1, vblank wait=9.666667ms.
            row=[2000000,7000000,16666667,1000000,2100000,2200000,2500000,3000000,6000000,6000000,10,2]
            later=[x+33333333 if i<10 else x for i,x in enumerate(row)]
            path.write_text(','.join(map(str,row))+'\n'+','.join(map(str,later))+'\n')
            result=m.summarize(path)
            self.assertAlmostEqual(result['stages_ms']['decode']['avg'],3)
            self.assertAlmostEqual(result['stages_ms']['queue']['avg'],.3)
            self.assertAlmostEqual(result['stages_ms']['parser']['avg'],.1)
            self.assertAlmostEqual(result['stages_ms']['render_submit']['avg'],1)
            self.assertEqual(result['renderer_frames'],{'NV12':2})
            row[7]=1000000 # decode begins before dequeue: reject hidden bad data
            path.write_text(','.join(map(str,row))+'\n'+','.join(map(str,later))+'\n')
            with self.assertRaises(ValueError):m.summarize(path)
    def test_incomplete(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'trace.csv';path.write_text('1,2,3\n')
            with self.assertRaises(ValueError):m.summarize(path)
if __name__=='__main__':unittest.main()
