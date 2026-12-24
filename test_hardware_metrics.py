import unittest
from validate_hardware import parse_trace,fnv

class TestTrace(unittest.TestCase):
    def trace(self):
        return '\n'.join(['BASE,1,100,20,1000,1,50,40']+[f'FRAME,{p},{i*100},{(i+1)*100},{d},{i*10},{p:x},128,1,200,25,1000,1,60,45' for i,(p,d) in enumerate([(0,1),(100,1),(0,-1),(100,1)])]+['DONE,4'])
    def test_pass(self):
        r=parse_trace(self.trace(),[0,100],{0:100,100:100},{0:0,100:100});self.assertTrue(r['hashes_verified']);self.assertTrue(r['boundary_target_met']);self.assertEqual(r['peak_sampled_dxgi_local'],200);self.assertEqual(len(r['turns']),2)
    def test_bad_hash(self):
        with self.assertRaises(ValueError):parse_trace(self.trace(),[0,100],{0:100,100:100},{0:1,100:100})
    def test_incomplete(self):
        with self.assertRaises(ValueError):parse_trace(self.trace().replace('DONE,4','DONE,3'),[0,100],{0:100,100:100})
    def test_timing_miss(self):
        s=self.trace().replace(',0,200,300,-1,20,',',0,200,300,-1,29,') # first change insufficient alone; explicit late turn
        s=s.replace('FRAME,0,200,300,-1,29,','FRAME,0,200,300,-1,40,').replace('FRAME,100,300,400,1,30,','FRAME,100,300,400,1,50,')
        self.assertFalse(parse_trace(s,[0,100],{0:100,100:100})['boundary_target_met'])
    def test_fnv(self):self.assertEqual(fnv(b'hello'),0xa430d84680aabd0b)
if __name__=='__main__':unittest.main(verbosity=2)
