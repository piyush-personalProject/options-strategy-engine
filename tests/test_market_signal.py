import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parents[1]/'bridge'))
from market_signal import _rsi
class SignalTest(unittest.TestCase):
    def test_rsi_bounds(self):
        self.assertEqual(_rsi(list(range(1,40))),100)
        self.assertLess(_rsi(list(range(40,1,-1))),10)
if __name__=='__main__':unittest.main()
