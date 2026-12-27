import sys, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parents[1]/'bridge'))
from tiger_adapter import normalize_chain, choose_expiry
from datetime import date,timedelta
class TigerAdapterTest(unittest.TestCase):
    def test_normalize_filters_and_zero_greeks(self):
        rows=[{'strike':180,'bid_price':6.8,'ask_price':7,'implied_vol':.42,'put_call':'CALL','volume':10,'open_interest':100},
              {'strike':300,'bid_price':1,'ask_price':1.1,'implied_vol':.4,'put_call':'CALL','volume':10,'open_interest':100},
              {'strike':175,'bid_price':0,'ask_price':1,'implied_vol':.4,'put_call':'PUT','volume':10,'open_interest':100}]
        out=normalize_chain(rows,180,45)
        self.assertEqual(len(out),1); self.assertEqual(out[0]['delta'],0)
    def test_choose_expiry_after_horizon(self):
        rows=[{'date':(date.today()+timedelta(days=d)).isoformat()} for d in (7,37,90)]
        self.assertEqual(choose_expiry(rows,30)[0],37)
if __name__=='__main__': unittest.main()
