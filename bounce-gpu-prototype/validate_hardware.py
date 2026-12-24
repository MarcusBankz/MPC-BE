"""Windows hardware harness orchestrator. No display/presentation claims.
Run with matching FFmpeg DLLs on PATH and built native_gpu_smoke.exe.
"""
import argparse, csv, json, pathlib, subprocess, tempfile, threading, math, sys
from reverse_h264 import ReverseH264, run_bounded

POOL_CAP=256*1024*1024

def fnv(data):
    h=14695981039346656037
    for b in data: h=((h^b)*1099511628211)&0xffffffffffffffff
    return h

def require(ok, message):
    if not ok: raise ValueError(message)

def parse_trace(text, pts, durations, hashes=None):
    base=None; frames=[]; done=None
    for row in csv.reader(text.splitlines()):
        if not row: continue
        if row[0]=='BASE':
            require(base is None and not frames and len(row)==8,'invalid BASE');base=list(map(int,row[1:]))
        elif row[0]=='FRAME':
            require(base is not None and done is None and len(row)==15,'invalid FRAME');frames.append([int(v,16 if i==5 else 10) for i,v in enumerate(row[1:])])
        elif row[0]=='DONE':
            require(done is None and len(row)==2,'invalid DONE');done=int(row[1])
        else: raise ValueError('unknown trace row: '+str(row))
    expected=pts+pts[-2::-1]+pts[1:];require(base is not None and done==len(frames)==len(expected),'incomplete trace')
    clock=0; direction=1; prev=None; intervals=[]; turns=[]; lateness=[]
    for i,(f,p) in enumerate(zip(frames,expected)):
        media,start,stop,d,elapsed,digest,charge,dxgi,local,nonlocal_,budget,process,ws,private=f
        require(media==p and start==clock and stop-start==durations[p],'PTS/order/clock mismatch')
        newdir=direction if i==0 else (1 if p>expected[i-1] else -1)
        require(d==newdir,'direction mismatch');require(0<charge<=POOL_CAP,'pool charge cap exceeded')
        require(elapsed>=0 and (prev is None or elapsed>=prev),'nonmonotonic measured time')
        if hashes is not None: require(digest==hashes[p],f'frame hash mismatch at PTS {p}')
        lateness.append(elapsed-start/10)
        if prev is not None:
            gap=elapsed-prev; intervals.append(gap)
            if newdir!=direction:
                nominal=(frames[i-1][2]-frames[i-1][1])/10
                turns.append({'media_pts':p,'gap_us':gap,'nominal_us':nominal,'extra_us':gap-nominal})
        prev=elapsed;direction=newdir;clock=stop
    def pct(v,q): return sorted(v)[max(0,math.ceil(len(v)*q)-1)] if v else None
    def peak(index, flag):
        values=[f[index] for f in frames if f[flag]];return max(values) if values else None
    return {'frames':len(frames),'hashes_verified':hashes is not None,'peak_pool_charge':max(f[6] for f in frames),
            'baseline_dxgi_local':base[1] if base[0] else None,'peak_sampled_dxgi_local':peak(8,7),
            'peak_sampled_dxgi_nonlocal':peak(9,7),'baseline_working_set':base[5] if base[4] else None,
            'peak_sampled_working_set':peak(12,11),'peak_sampled_private_bytes':peak(13,11),
            'interval_us':{'p50':pct(intervals,.50),'p95':pct(intervals,.95),'p99':pct(intervals,.99),'max':max(intervals,default=None)},
            'turns':turns,'max_lateness_us':max(lateness),'boundary_target_met':all(t['extra_us']<=t['nominal_us'] for t in turns)}

def make_fixture(path,size,rate,vfr=False):
    extra=['-vf','setpts=N+floor(N/3)','-fps_mode','vfr'] if vfr else []
    subprocess.run(['ffmpeg','-v','error','-f','lavfi','-i',f'testsrc2=size={size}:rate={rate}','-frames:v','90','-c:v','libx264','-g','15','-keyint_min','15','-sc_threshold','0','-bf','3','-pix_fmt','yuv420p',*extra,'-y',str(path)],check=True,timeout=180)

def run(args):
    out=pathlib.Path(args.out).resolve();out.mkdir(parents=True,exist_ok=True);exe=pathlib.Path(args.exe).resolve(strict=True)
    summary={};failures=[]
    with tempfile.TemporaryDirectory() as tmp:
        for name,size,rate,vfr in [('cfr','160x96',30,False),('vfr','160x96',30,True),('hd60','1920x1080',60,False)]+([('uhd60','3840x2160',60,False)] if args.uhd else []):
            path=pathlib.Path(tmp)/(name+'.mp4');summary[name]={}
            try:
                make_fixture(path,size,rate,vfr);r=ReverseH264(path,threading.Event());pts=sorted(r.durations)
                ix=subprocess.run([str(exe.with_name('native_index_smoke.exe')),str(path)],capture_output=True,text=True,timeout=180)
                (out/f'{name}-index.txt').write_text(ix.stdout+ix.stderr);require(ix.returncode==0,'native index smoke failed')
                if args.preflight:
                    summary[name]['index']='passed';continue
                # Stream software reference via framehash with FNV unavailable in FFmpeg;
                # bounded Python readback only for small fixtures, large fixtures use timing.
                if name in ('cfr','vfr'):
                    raw=run_bounded(['ffmpeg','-v','error','-i',str(path),'-an','-pix_fmt','yuv420p','-fps_mode','passthrough','-f','rawvideo','pipe:1'],len(pts)*r.frame_bytes,threading.Event())
                    require(len(raw)==len(pts)*r.frame_bytes,'reference length');hashes={p:fnv(raw[i*r.frame_bytes:(i+1)*r.frame_bytes]) for i,p in enumerate(pts)}
                else: hashes=None
                for mode in (['hash','timing'] if hashes else ['timing']):
                    try:
                        proc=subprocess.run([str(exe),str(path),mode],capture_output=True,text=True,timeout=180)
                        (out/f'{name}-{mode}.csv').write_text(proc.stdout);(out/f'{name}-{mode}.stderr.txt').write_text(proc.stderr)
                        require(proc.returncode==0,f'native exit {proc.returncode}');report=parse_trace(proc.stdout,pts,r.durations,hashes if mode=='hash' else None);summary[name][mode]=report
                        if mode=='timing' and not report['boundary_target_met']: failures.append(f'{name}: boundary target missed')
                        print(name,mode,'trace validated')
                    except Exception as e: failures.append(f'{name}/{mode}: {e}');summary[name][mode]={'error':str(e)}
            except Exception as e: failures.append(f'{name}: {e}');summary[name]['error']=str(e)
    report={'scope':'CPU packet-index preflight only' if args.preflight else 'hardware sample consumption only, not renderer presentation','results':summary,'failures':failures}
    (out/'summary.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2));return int(bool(failures))

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--exe',required=True);p.add_argument('--out',default='hardware-results');p.add_argument('--uhd',action='store_true');p.add_argument('--preflight',action='store_true');sys.exit(run(p.parse_args()))
