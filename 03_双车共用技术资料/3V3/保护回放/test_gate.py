import unittest
from trace_gate import Gate

class Tests(unittest.TestCase):
    def setUp(self):
        self.g=Gate({'rc':500,'joint':20})
        self.s=self.g.step
        self.assertEqual(self.s(0,'rc'),('BLOCK',['joint']))
        self.assertEqual(self.s(0,'joint',action='arm')[0],'WAIT')
        self.s(1,action='neutral')
        self.assertEqual(self.s(2,action='arm')[0],'ARMED')

    def test_expiry(self):
        self.assertEqual(self.s(20)[0],'ARMED')
        self.assertEqual(self.s(21),('BLOCK',['joint']))
        self.assertEqual(self.s(22,'joint',action='arm')[0],'WAIT')
        self.s(23,action='neutral')
        self.assertEqual(self.s(24,action='arm')[0],'ARMED')

    def test_unobserved_gap(self):
        self.assertEqual(self.s(21,'joint')[0],'WAIT')

    def test_rc_stale(self):
        for t in range(10,501,10):
            self.assertEqual(self.s(t,'joint')[0],'ARMED')
        self.assertEqual(self.s(501),('BLOCK',['rc']))

    def test_invalid(self):
        self.assertEqual(self.s(3,'joint',False)[0],'BLOCK')

    def test_stop(self):
        self.s(3,action='stop')
        self.assertEqual(self.s(4,action='arm')[0],'WAIT')

    def test_bad_log(self):
        with self.assertRaises(ValueError):self.s(1)
        with self.assertRaises(ValueError):self.s(3,'not_registered')

    def test_each_wheel_and_joint(self):
        for names in [['rc','L','R'],['rc']+['can%d_%s'%(i,n) for i in range(4) for n in ('wheel','joint')]]:
            for lost in names:
                g=Gate(dict.fromkeys(names,20))
                for name in names:g.step(0,name)
                g.step(1,action='neutral')
                g.step(2,action='arm')
                for name in names:
                    if name!=lost:g.step(10,name)
                self.assertEqual(g.step(21),('BLOCK',[lost]))
if __name__=='__main__':unittest.main()
