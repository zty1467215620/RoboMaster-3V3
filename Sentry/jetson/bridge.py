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
            if b[2] != 1 or b[3] > 24 or n != 32 + 18*b[3]:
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
                yield dict(ms=ms, seq=seq, rx=[a,c], lost=[x,y], flags=flags,
                           nodes=nodes, bad=self.bad)
            del b[:n]


def demo(t):
    nodes = []
    for i in range(10):
        gap = max(0, t % 120 - 80)*100 if i == 2 else 0
        nodes.append(dict(bus=1+i//5, id=(0x51 if i<5 else 0x201)+i%5,
                          age=gap+i, count=20*t-gap//5,
                          data=struct.pack('>HHI', int(3000+2000*math.sin(t/9+i)),i,t).hex(' ').upper()))
    return dict(ms=t*100, seq=t%65536, rx=[sum(n['count'] for n in nodes[:5]),100*t],
                lost=[0,0], flags=0, nodes=nodes, bad=0)


class Store:
    def __init__(self, mode, mapping, record=None):
        self.mode, self.mapping, self.record = mode, mapping, record
        self.last, self.at, self.error = None, 0, ''
        self.lock = threading.Lock()
        self.history = []

    def update(self, f):
        if self.record:
            self.record.write(json.dumps(f)+'\n')
            self.record.flush()
        with self.lock:
            prev = self.last
            dt = (f['ms']-prev['ms']) & 0xffffffff if prev else 0
            rate = [None,None]
            if 0 < dt <= 2000 and (f['seq']-prev['seq']) % 65536 in range(1,22):
                rate = [round(((v-w)&0xffffffff)*1000/dt) for v,w in zip(f['rx'],prev['rx'])]
            else:
                self.history.clear()
            self.history = (self.history+[rate])[-60:]
            self.last, self.at, self.error = f, time.monotonic(), ''

    def read(self):
        with self.lock:
            lag = round((time.monotonic()-self.at)*1000) if self.last else None
            return dict(frame=self.last, mode=self.mode, lag=lag, mapping=self.mapping,
                        history=self.history, error=self.error,
                        online=lag is not None and lag<600 and not self.error)


def serial_loop(port, store):
    import serial
    while True:
        try:
            parser = Parser()
            with serial.Serial(port,115200,timeout=.1) as dev:
                while True:
                    for f in parser.feed(dev.read(max(1,dev.in_waiting))):
                        store.update(f)
        except (OSError, serial.SerialException) as exc:
            with store.lock:
                store.error = str(exc)
            time.sleep(1)


def serve(store, port):
    page = (ROOT/'index.html').read_bytes()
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
    mapping=json.loads(args.map.read_text('utf-8-sig')) if args.map else {}
    if not isinstance(mapping,dict) or not all(
        re.fullmatch(r'[12]:[0-7][0-9A-F]{2}',k) and isinstance(v,str) and v.strip()
        for k,v in mapping.items()):
        p.error('mapping must use e.g. 1:051 with nonempty names')
    if args.demo:
        mapping=json.loads((ROOT/'demo.json').read_text('utf-8-sig'))
    if args.replay and args.record:
        p.error('recording a replay is disabled')
    if args.serial:
        import serial
    store=Store('demo' if args.demo else 'live' if args.serial else 'replay',
                mapping,args.record.open('x',encoding='utf8') if args.record else None)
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
