"""Read-only telemetry bridge. The HTTP service has no write endpoint."""
import argparse
import binascii
import json
import math
import re
from pathlib import Path
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parents[1]/'03_双车共用技术资料/3V3/STM32Common/build/serial_lib'))


class Parser:
    def __init__(self):
        self.buf = bytearray()
        self.bad = 0

    def feed(self, chunk):
        b = self.buf
        b.extend(chunk)
        while len(b) >= 6:
            if b[:2] != b'RM':
                del b[0]
                continue
            n = int.from_bytes(b[4:6], 'little')
            if b[2] not in (1,2) or b[3] > 24 or n != (32 if b[2]==1 else 56) + 18*b[3]:
                del b[0]
                self.bad += 1
                continue
            if len(b) < n:
                break
            if binascii.crc_hqx(b[:n-2], 0xffff) != int.from_bytes(b[n-2:n], 'little'):
                self.bad += 1
                del b[0]
                continue
            seq, ms, a, c, x, y, flags = struct.unpack_from('<HIIIIIB', b, 6)
            nodes = []
            for i in range(b[3]):
                bus, size, ident, age, count, raw = struct.unpack_from('<BBHHI8s', b, 30+18*i)
                if bus not in (1, 2) or size > 8 or ident > 2047:
                    self.bad += 1
                    break
                nodes.append(dict(bus=bus, id=ident, age=age, count=count,
                                  data=raw[:size].hex(' ').upper()))
            else:
                imu=None
                if b[2]==2:
                    valid,stage,errors,samples,age,*axes=struct.unpack_from('<BBHII6h',b,n-26)
                    imu=dict(valid=valid==1 and age<=50,stage=stage,errors=errors,
                             samples=samples,age=age if valid else None,
                             axes=[round(x*(6*9.80665 if i<3 else 2000)/32768,4)
                                   for i,x in enumerate(axes)] if valid==1 and age<=50 else None)
                yield dict(version=b[2],imu=imu,ms=ms, seq=seq, rx=[a,c], lost=[x,y], flags=flags,
                           nodes=nodes, bad=self.bad)
            del b[:n]


def demo(t):
    nodes = []
    for i in range(10):
        gap = max(0, t % 120 - 80)*100 if i == 2 else 0
        nodes.append(dict(bus=1+i//5, id=(0x51 if i<5 else 0x201)+i%5,
                          age=gap+i, count=20*t-gap//5,
                          data=struct.pack('>HHI', int(3000+2000*math.sin(t/9+i)),i,t).hex(' ').upper()))
    axes=[round(x,3) for x in (1.4*math.sin(t/8),math.cos(t/7),9.8+.3*math.sin(t/4),
                                30*math.sin(t/6),12*math.cos(t/4),20*math.sin(t/14))]
    imu=dict(valid=True,stage=18,errors=0,samples=t*10,age=3,axes=axes)
    return dict(imu=imu,version=2,ms=t*100, seq=t%65536, rx=[sum(n['count'] for n in nodes[:5]),100*t],
                lost=[0,0], flags=0, nodes=nodes, bad=0)


def unique(pairs):
    result={}
    for key,val in pairs:
        if key in result:
            raise ValueError('重复键 '+key)
        result[key]=val
    return result


def load_map(path):
    data=json.loads(path.read_text('utf-8-sig'),object_pairs_hook=unique)
    if not isinstance(data,dict) or len(data)>24:
        raise ValueError('最多 24 项')
    names,limits={},{}
    for key,item in data.items():
        if not re.fullmatch(r'[12]:[0-7][0-9A-F]{2}',key):
            raise ValueError('无效总线或 ID '+key)
        if isinstance(item,str):
            item={'name':item}
        if not isinstance(item,dict) or set(item)-{'name','timeout_ms'}:
            raise ValueError('无效配置 '+key)
        name,limit=item.get('name'),item.get('timeout_ms',20)
        if not isinstance(name,str) or not 1<=len(name.strip())<=48 or type(limit)!=int or not 1<=limit<=60000:
            raise ValueError('检查名称或超时 '+key)
        names[key],limits[key]=name.strip(),limit
    return names,limits


def key_of(n):
    return f"{n['bus']}:{n['id']:03X}"


class Store:
    def __init__(self, mode, mapping, record=None):
        self.mode, self.mapping, self.record = mode, mapping, record
        self.last, self.at, self.error = None, 0, ''
        self.lock = threading.Lock()
        self.history = []
        self.trends=[]
        self.limits={}
        self.received=self.missing=self.duplicates=self.resets=0
        self.rates={}
        self.max_gap=0
        self.bad=0

    def update(self, f):
        if self.record:
            self.record.write(json.dumps(f)+'\n')
            self.record.flush()
        with self.lock:
            self.bad=max(self.bad,f.get("bad",0))
            prev = self.last
            dt = (f['ms']-prev['ms']) & 0xffffffff if prev else 0
            rate = [None,None]
            self.received+=1
            seq=(f['seq']-prev['seq'])%65536 if prev else 0
            if prev and dt==0 and seq==0:
                self.duplicates+=1
                return
            self.rates={}
            if 0<dt<0x80000000 and 0<seq<32768:
                self.max_gap=max(dt,self.max_gap)
                self.missing+=seq-1
                prior={key_of(n):n['count'] for n in prev['nodes']}
                for node in f['nodes']:
                    key=key_of(node)
                    if key in prior:
                        self.rates[key]=round(((node['count']-prior[key])&0xffffffff)*1000/dt,1)
                rate = [round(((v-w)&0xffffffff)*1000/dt) for v,w in zip(f['rx'],prev['rx'])]
            else:
                if prev:
                    self.resets+=1
                self.history.clear()
                self.trends.clear()
            if seq>1 and self.trends:
                self.trends.append(None)
            imu=f.get('imu')
            self.trends=(self.trends+[[int(f['ms']),*map(float,imu['axes'])] if imu and imu['valid'] else None])[-120:]
            self.history = (self.history+[rate])[-60:]
            self.last, self.at, self.error = f, time.monotonic(), ''

    def read(self):
        with self.lock:
            lag = round((time.monotonic()-self.at)*1000) if self.last else None
            return dict(frame=self.last, mode=self.mode, lag=lag, mapping=self.mapping,
                        trends=self.trends,limits=self.limits,rates=self.rates,
                        quality=dict(received=self.received,missing=self.missing,duplicates=self.duplicates,
                                     resets=self.resets,max_gap=self.max_gap,bad=self.bad),
                        history=self.history, error=self.error,
                        online=lag is not None and lag<600 and not self.error)


def serial_loop(port, store):
    import serial
    while True:
        try:
            parser = Parser()
            parser.bad=store.bad
            with serial.Serial(port,115200,timeout=.1) as dev:
                while True:
                    for f in parser.feed(dev.read(max(1,dev.in_waiting))):
                        store.update(f)
                    with store.lock:
                        store.bad=parser.bad
        except (OSError, serial.SerialException) as exc:
            with store.lock:
                store.error = str(exc)
            time.sleep(1)


def serve(store, port):
    page = (ROOT/'index.html').read_bytes().replace(b'<!--EXT-->',(ROOT/'panel.html').read_bytes())
    class Handler(BaseHTTPRequestHandler):
        def log_message(self,*args):
            pass

        def do_GET(self):
            if self.path == '/':
                data, mime = page,'text/html; charset=utf-8'
            elif self.path == '/api/status':
                data, mime = json.dumps(store.read()).encode(),'application/json'
            else:
                return self.send_error(404)
            self.send_response(200)
            self.send_header('Content-Type',mime)
            self.send_header('Cache-Control','no-store')
            self.send_header('Content-Length',str(len(data)))
            self.end_headers()
            self.wfile.write(data)
    return ThreadingHTTPServer(('127.0.0.1',port),Handler)


if __name__ == '__main__':
    p=argparse.ArgumentParser()
    source=p.add_mutually_exclusive_group(required=True)
    source.add_argument('--demo',action='store_true')
    source.add_argument('--serial')
    source.add_argument('--replay',type=Path)
    p.add_argument('--map',type=Path)
    p.add_argument('--record',type=Path)
    p.add_argument('--port',type=int,default=8765)
    p.add_argument('--open',action='store_true')
    args=p.parse_args()
    try:
        mapping,limits=load_map(args.map) if args.map else ({},{})
    except (OSError,ValueError) as e:
        p.error(str(e))
    if not isinstance(mapping,dict) or not all(
        re.fullmatch(r'[12]:[0-7][0-9A-F]{2}',k) and isinstance(v,str) and v.strip()
        for k,v in mapping.items()):
        p.error('mapping must use e.g. 1:051 with nonempty names')
    if args.demo and not args.map:
        mapping,limits=load_map(ROOT/'demo.json')
    if args.replay and args.record:
        p.error('recording a replay is disabled')
    if args.serial:
        import serial
    store=Store('demo' if args.demo else 'live' if args.serial else 'replay',
                mapping,args.record.open('x',encoding='utf8') if args.record else None)
    store.limits=limits
    server=serve(store,args.port)
    def worker():
        if args.serial:
            return serial_loop(args.serial,store)
        if args.replay:
            with args.replay.open(encoding='utf8') as log:
                for line in log:
                    store.update(json.loads(line))
                    time.sleep(.1)
            with store.lock:
                store.error='回放结束'
            return
        t=0
        while True:
            store.update(demo(t))
            t+=1
            time.sleep(.1)
    threading.Thread(target=worker,daemon=True).start()
    print('http://127.0.0.1:'+str(server.server_port),flush=True)
    if args.open:
        import webbrowser
        webbrowser.open('http://127.0.0.1:'+str(server.server_port))
    server.serve_forever()
