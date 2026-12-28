import importlib.util, unittest
spec=importlib.util.spec_from_file_location('server','bridge/server.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
class CohortTest(unittest.TestCase):
    def test_trading_days_skip_weekend(self):
        self.assertEqual(m.add_trading_days('2026-12-18',1),'2026-12-21')
        self.assertEqual(m.add_trading_days('2026-12-16',5),'2026-12-23')
    def test_summary_calibration(self):
        samples=[
            {'score':55,'view':'range','strategy':'Iron Condor','pnl':10,'conservativePnl':-20,'conservativeReturnOnMaxLossPct':-4},
            {'score':75,'view':'bearish','strategy':'Bear Put Spread','pnl':100,'conservativePnl':60,'conservativeReturnOnMaxLossPct':12},
            {'score':85,'view':'bearish','strategy':'Bear Put Spread','pnl':50,'conservativePnl':30,'conservativeReturnOnMaxLossPct':6}]
        out=m.summarize_cohort(samples,[{'reason':'missing'}])
        self.assertEqual(out['summary']['n'],3)
        self.assertAlmostEqual(out['summary']['winRatePct'],66.666,places=2)
        self.assertEqual(out['scoreBuckets']['70-80']['avgConservativePnl'],60)
        self.assertEqual(out['skipped'],1)
if __name__=='__main__': unittest.main()
