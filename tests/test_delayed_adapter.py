import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parents[1]/'bridge'))
from delayed_adapter import normalize
class DelayedTest(unittest.TestCase):
    def test_array_payload(self):
        payload={'s':'ok','optionSymbol':['NVDA260213C00180000'],'side':['call'],'strike':[180],'bid':[6.8],'ask':[7.0],
        'iv':[.42],'delta':[.52],'gamma':[.018],'theta':[-.1],'vega':[.18],'volume':[100],'openInterest':[1000],
        'underlyingPrice':[180],'dte':[45],'expiration':[1771027200],'mid':[6.9]}
        out=normalize(payload,'2026-12-24')
        self.assertEqual(out['spot'],180); self.assertEqual(out['chain'][0]['identifier'],'NVDA260213C00180000')
if __name__=='__main__': unittest.main()
