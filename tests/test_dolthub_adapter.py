import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parents[1]/'bridge'))
from dolthub_adapter import normalize
class DoltHubTest(unittest.TestCase):
    def test_normalize_and_parity_spot(self):
        rows=[]
        for strike,call,put in [(90,12,2),(100,6,6),(110,2,12)]:
            rows.append({'expiration':'2027-01-29','strike':strike,'call_put':'Call','bid':call-.1,'ask':call+.1,'vol':.3,'delta':.5,'gamma':.02,'theta':-.05,'vega':.1})
            rows.append({'expiration':'2027-01-29','strike':strike,'call_put':'Put','bid':put-.1,'ask':put+.1,'vol':.3,'delta':-.5,'gamma':.02,'theta':-.05,'vega':.1})
        out=normalize(rows,'AAPL','2026-12-23',30)
        self.assertAlmostEqual(out['spot'],100)
        self.assertEqual(out['expiryDays'],37)
        self.assertEqual(out['chain'][0]['identifier'],'AAPL270129C00090000')
if __name__=='__main__': unittest.main()
