import hashlib, pathlib, subprocess, tempfile, threading, unittest, time
from reverse_h264 import *

class TestReverse(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory(); cls.root=pathlib.Path(cls.temp.name)
        cls.cancel=threading.Event()
        for name,extra in [('cfr',[]),('vfr',['-vf',"setpts='N+floor(N/3)'",'-fps_mode','vfr']),('open',['-x264-params','open-gop=1'])]:
            subprocess.run(['ffmpeg','-v','error','-f','lavfi','-i','testsrc2=size=160x96:rate=30','-frames:v','90','-c:v','libx264','-g','15','-keyint_min','15','-sc_threshold','0','-bf','3','-pix_fmt','yuv420p',*extra,'-y',str(cls.root/(name+'.mp4'))],check=True)
    @classmethod
    def tearDownClass(cls): cls.temp.cleanup()
    def verify(self,name):
        path=self.root/(name+'.mp4'); r=ReverseH264(path,self.cancel)
        raw=run_bounded(['ffmpeg','-v','error','-i',str(path),'-an','-pix_fmt','yuv420p','-fps_mode','passthrough','-f','rawvideo','pipe:1'],90*r.frame_bytes,self.cancel)
        pts=sorted(r.durations); self.assertEqual(len(pts),90)
        hashes={p:hashlib.sha256(raw[i*r.frame_bytes:(i+1)*r.frame_bytes]).digest() for i,p in enumerate(pts)}
        output=[]
        # Walk backwards through independently decoded windows, including partial GOPs.
        for hi in range(90,0,-11):
            lo=max(0,hi-11); bound=pts[hi] if hi<len(pts) else pts[-1]+r.durations[pts[-1]]
            frames=r.decode(pts[lo],bound,7,self.cancel,max_frames=45)
            self.assertEqual([f.pts for f in frames],list(reversed(pts[lo:hi])))
            for f in frames:
                self.assertEqual(f.generation,7); self.assertEqual(f.duration,r.durations[f.pts]); self.assertEqual(hashlib.sha256(f.pixels).digest(),hashes[f.pts])
            output.extend(f.pts for f in frames)
        self.assertEqual(output,list(reversed(pts)))
        return r
    def test_cfr(self): self.verify('cfr')
    def test_vfr(self): self.assertGreater(len(set(self.verify('vfr').durations.values())),2)
    def test_bounds(self):
        r=ReverseH264(self.root/'cfr.mp4',self.cancel)
        for kw in [dict(max_frames=1),dict(max_packet_bytes=1),dict(max_decoded_bytes=1)]:
            with self.assertRaises(BudgetExceeded): r.decode(0,5000000,1,self.cancel,**kw)
        with self.assertRaises(BudgetExceeded): ReverseH264(self.root/'cfr.mp4',self.cancel,max_index_bytes=100)
    def test_cancel(self):
        r=ReverseH264(self.root/'cfr.mp4',self.cancel); flag=threading.Event(); flag.set()
        with self.assertRaises(Cancelled): r.decode(0,5000000,1,flag)
    def test_inflight_cancel(self):
        flag=threading.Event(); t=threading.Timer(.1,flag.set); t.start()
        try:
            with self.assertRaises(Cancelled): run_bounded(['ffmpeg','-v','error','-re','-f','lavfi','-i','testsrc2=size=160x96:rate=30','-t','30','-f','null','-'],1024,flag)
        finally: t.cancel(); t.join()
    def test_open_gop(self):
        with self.assertRaises(Unsupported):
            r=ReverseH264(self.root/'open.mp4',self.cancel); r.decode(0,30000000,1,self.cancel)
    def test_file_change(self):
        path=self.root/'changed.mp4'; path.write_bytes((self.root/'cfr.mp4').read_bytes()); r=ReverseH264(path,self.cancel)
        with path.open('ab') as f: f.write(b'changed')
        with self.assertRaises(DecodeError): r.decode(0,5000000,1,self.cancel)
if __name__=='__main__': unittest.main(verbosity=2)
