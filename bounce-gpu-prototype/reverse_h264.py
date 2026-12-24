"""Bounded software reference backend: local progressive AVC/MP4, IDR GOPs.
Not a Windows renderer or production libavcodec binding. Times are 100 ns ticks.
"""
from dataclasses import dataclass
from fractions import Fraction
import json, pathlib, re, subprocess, threading, time

class DecodeError(Exception): pass
class BudgetExceeded(DecodeError): pass
class Cancelled(DecodeError): pass
class Unsupported(DecodeError): pass


def run_bounded(args, limit, cancel, data=None, timeout=30):
    if cancel.is_set(): raise Cancelled()
    p = subprocess.Popen(args, stdin=subprocess.PIPE if data is not None else subprocess.DEVNULL,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    out, err = bytearray(), bytearray()
    exceeded = threading.Event()
    def reader(pipe, buf, cap):
        try:
            while True:
                block = pipe.read1(65536)
                if not block: break
                if len(buf)+len(block)>cap:
                    exceeded.set(); break
                buf.extend(block)
        finally: pipe.close()
    def writer():
        try:
            p.stdin.write(data)
        except (BrokenPipeError, OSError): pass
        finally: p.stdin.close()
    threads=[threading.Thread(target=reader,args=(p.stdout,out,limit)),threading.Thread(target=reader,args=(p.stderr,err,262144))]
    if data is not None: threads.append(threading.Thread(target=writer))
    for t in threads: t.start()
    start=time.monotonic(); failure=None
    try:
        while p.poll() is None:
            if cancel.is_set(): failure=Cancelled(); break
            if exceeded.is_set(): failure=BudgetExceeded('subprocess output'); break
            if time.monotonic()-start>timeout: failure=DecodeError('timeout'); break
            time.sleep(.005)
    finally:
        if p.poll() is None: p.kill()
        p.wait()
        for t in threads: t.join()
    if cancel.is_set(): raise Cancelled()
    if exceeded.is_set(): raise BudgetExceeded('subprocess output')
    if failure: raise failure
    if p.returncode: raise DecodeError(err.decode(errors='replace')[-2000:])
    return out

@dataclass(frozen=True)
class Packet:
    pts:int; dts:int; pos:int; size:int; duration:int; key:bool
@dataclass(frozen=True)
class Frame:
    pts:int; duration:int; generation:int; pixels:bytes

def avcc_config(raw):
    if len(raw)<7 or raw[0]!=1: raise Unsupported('not AVC configuration')
    n=(raw[4]&3)+1; i=6; params=bytearray()
    for count in (raw[5]&31, None):
        if count is None:
            if i>=len(raw): raise Unsupported('missing PPS')
            count=raw[i]; i+=1
        for _ in range(count):
            if i+2>len(raw): raise Unsupported('bad parameter set')
            size=int.from_bytes(raw[i:i+2],'big'); i+=2
            if not size or i+size>len(raw): raise Unsupported('bad parameter set')
            params.extend(b'\0\0\0\1'+raw[i:i+size]); i+=size
    return n,params

def nals(data,n):
    i=0
    while i<len(data):
        if i+n>len(data): raise Unsupported('truncated NAL length')
        size=int.from_bytes(data[i:i+n],'big'); i+=n
        if not size or i+size>len(data): raise Unsupported('truncated NAL')
        yield data[i:i+size]; i+=size

class ReverseH264:
    def __init__(self,path,cancel,max_index_bytes=8*1024*1024):
        self.path=pathlib.Path(path).resolve(strict=True)
        if not self.path.is_file(): raise Unsupported('local regular file required')
        st=self.path.stat(); self.identity=(st.st_size,st.st_mtime_ns,st.st_ino)
        def probe(extra):
            return json.loads(run_bounded(['ffprobe','-v','error','-select_streams','v:0',*extra,'-of','json',str(self.path)],max_index_bytes,cancel))
        meta=probe(['-show_streams','-show_data','-show_format']); s=meta['streams'][0]
        if s['codec_name']!='h264' or s.get('codec_tag_string')!='avc1' or 'mp4' not in meta['format']['format_name'] or s.get('field_order')!='progressive' or s.get('pix_fmt')!='yuv420p' or int(s.get('start_pts',-1))!=0:
            raise Unsupported('requires zero-start progressive 8-bit avc1 MP4')
        self.w,self.h=int(s['width']),int(s['height']); self.frame_bytes=self.w*self.h*3//2
        if self.w%2 or self.h%2 or self.w<=0 or self.h<=0: raise Unsupported('dimensions')
        raw=bytearray()
        for line in s['extradata'].splitlines():
            if ':' in line: raw.extend(bytes.fromhex(line.split(':',1)[1].strip().split('  ',1)[0]))
        self.n,self.params=avcc_config(raw)
        tb=Fraction(s['time_base'])*10_000_000
        def ticks(v): return round(int(v)*tb)
        rows=probe(['-show_packets','-show_entries','packet=pts,dts,pos,size,duration,flags'])['packets']
        try:
            self.packets=[Packet(ticks(x['pts']),ticks(x['dts']),int(x['pos']),int(x['size']),ticks(x['duration']),'K' in x['flags']) for x in rows]
        except (KeyError,ValueError) as e: raise Unsupported('missing indexed timestamps or file offsets') from e
        if not self.packets or not self.packets[0].key: raise Unsupported('initial random access')
        if any(p.pos<0 or p.size<=0 or p.pos+p.size>st.st_size or p.duration<=0 for p in self.packets): raise Unsupported('invalid packet index')
        if any(a.dts>=b.dts for a,b in zip(self.packets,self.packets[1:])): raise Unsupported('nonmonotonic DTS')
        pts=sorted(p.pts for p in self.packets)
        if pts[0]!=0 or len(set(pts))!=len(pts): raise Unsupported('unsupported PTS layout')
        self.durations={a:b-a for a,b in zip(pts,pts[1:])}; self.durations[pts[-1]]=next(p.duration for p in self.packets if p.pts==pts[-1])
        starts=[i for i,p in enumerate(self.packets) if p.key]+[len(self.packets)]
        self.groups=list(zip(starts,starts[1:]))
        last=-1
        for a,b in self.groups:
            lo=min(p.pts for p in self.packets[a:b]); hi=max(p.pts for p in self.packets[a:b])
            if lo<=last or lo!=self.packets[a].pts: raise Unsupported('overlapping/open GOP presentation')
            last=hi
    def decode(self,lo,hi,generation,cancel,max_frames=120,max_packet_bytes=16*1024*1024,max_decoded_bytes=256*1024*1024):
        if cancel.is_set(): raise Cancelled()
        if not 0<=lo<hi or min(max_frames,max_packet_bytes,max_decoded_bytes)<=0: raise ValueError('window/budget')
        st=self.path.stat()
        if (st.st_size,st.st_mtime_ns,st.st_ino)!=self.identity: raise DecodeError('source changed')
        groups=[(a,b) for a,b in self.groups if any(lo<=p.pts<hi for p in self.packets[a:b])]
        count=sum(b-a for a,b in groups)
        if count>max_frames or 2*count*self.frame_bytes>max_decoded_bytes: raise BudgetExceeded('dependency frame budget')
        if sum(sum(p.size for p in self.packets[a:b])+len(self.params)+4*sum(p.size//(self.n+1) for p in self.packets[a:b]) for a,b in groups)>max_packet_bytes: raise BudgetExceeded('conservative Annex B packet budget')
        result=[]
        with self.path.open('rb') as f:
            for a,b in groups:
                elementary=bytearray(self.params)
                for i in range(a,b):
                    if cancel.is_set(): raise Cancelled()
                    p=self.packets[i]; f.seek(p.pos); data=f.read(p.size)
                    if len(data)!=p.size: raise DecodeError('short packet')
                    units=list(nals(data,self.n))
                    if i==a and not any((x[0]&31)==5 for x in units): raise Unsupported('key packet is not IDR')
                    if not any((x[0]&31) in (1,5) for x in units): raise Unsupported('packet has no supported VCL')
                    for unit in units: elementary.extend(b'\0\0\0\1'+unit)
                    if len(elementary)>max_packet_bytes: raise BudgetExceeded('Annex B payload')
                # Feed complete independent GOP, drain at EOF. FFmpeg emits display order.
                raw=run_bounded(['ffmpeg','-nostdin','-v','error','-xerror','-threads','1','-f','h264','-i','pipe:0','-an','-sn','-dn','-pix_fmt','yuv420p','-fps_mode','passthrough','-threads','1','-f','rawvideo','pipe:1'],(b-a)*self.frame_bytes,cancel,elementary)
                ordered=sorted(self.packets[a:b],key=lambda p:p.pts)
                if len(raw)!=len(ordered)*self.frame_bytes: raise DecodeError('decoded frame count mismatch')
                for i,p in enumerate(ordered):
                    if lo<=p.pts<hi: result.append(Frame(p.pts,self.durations[p.pts],generation,bytes(raw[i*self.frame_bytes:(i+1)*self.frame_bytes])))
        st=self.path.stat()
        if (st.st_size,st.st_mtime_ns,st.st_ino)!=self.identity: raise DecodeError('source changed')
        if cancel.is_set(): raise Cancelled()
        return sorted(result,key=lambda f:f.pts,reverse=True)
