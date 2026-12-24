import hashlib, subprocess, sys, tempfile, pathlib, threading
from reverse_h264 import ReverseH264, run_bounded

def test(exe, path):
    cancel=threading.Event(); r=ReverseH264(path,cancel); pts=sorted(r.durations)
    # Boundaries deliberately inside GOPs; both A and B included in plan.
    pts=pts[3:-4]
    trace=subprocess.check_output([exe],input=''.join(f'{p} {r.durations[p]}\n' for p in pts),text=True)
    source=run_bounded(['ffmpeg','-v','error','-i',str(path),'-an','-pix_fmt','yuv420p','-fps_mode','passthrough','-f','rawvideo','pipe:1'],len(r.durations)*r.frame_bytes,cancel)
    hashes={p:hashlib.sha256(source[i*r.frame_bytes:(i+1)*r.frame_bytes]).digest() for i,p in enumerate(sorted(r.durations))}
    prepared=[]; presented=[]; clock=0; requests=0
    for line in trace.splitlines():
        tag,a,b,c=line.split()
        if tag=='W':
            frames=r.decode(int(a),int(b),7,cancel,max_frames=45)
            if c=='F':frames.reverse()
            for frame in frames:
                assert hashlib.sha256(frame.pixels).digest()==hashes[frame.pts]
                prepared.append((frame.pts,frame.duration))
            requests+=1
        else:
            p,t,u=map(int,(a,b,c));assert prepared.pop(0)==(p,u-t);assert t==clock;clock=u;presented.append(p)
    assert not prepared and presented==pts+pts[-2::-1]+pts[1:]
    print(f'{path.name}: {len(presented)} presented frames, {requests} decoded windows, all hashes/order/timestamps match')

with tempfile.TemporaryDirectory() as d:
    for name,extra in [('cfr',[]),('vfr',['-vf',"setpts=N+floor(N/3)",'-fps_mode','vfr'])]:
        path=pathlib.Path(d)/(name+'.mp4')
        subprocess.run(['ffmpeg','-v','error','-f','lavfi','-i','testsrc2=size=160x96:rate=30','-frames:v','90','-c:v','libx264','-g','15','-keyint_min','15','-sc_threshold','0','-bf','3','-pix_fmt','yuv420p',*extra,'-y',str(path)],check=True)
        test(sys.argv[1],path)
