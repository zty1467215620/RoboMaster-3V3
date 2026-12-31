"""Offline trace checker. No connection to hardware, no actuation.
Input timestamp is monotonic receive time, not the time cached values were polled.
"""
import csv,sys,json
from pathlib import Path

class Gate:
    def __init__(self,limits):
        if not limits or any(type(v)!=int or v<=0 for v in limits.values()):
            raise ValueError('Each required stream needs a positive timeout in ms')
        self.limits=limits.copy()
        self.last={}
        self.now=-1
        self.ready=False
        self.armed=False

    def step(self,t,stream='',valid=True,action=''):
        if type(t)!=int or t<0 or t<self.now or (stream and stream not in self.limits):
            raise ValueError('Bad timestamp or unknown stream')
        if action not in ('','neutral','arm','stop'):
            raise ValueError('Unknown action')
        self.now=t
        # Detect an elapsed timeout even when the next row is the recovery frame.
        if self.missing():
            self.ready=self.armed=False
        if stream:
            if valid:
                self.last[stream]=t
            else:
                self.last.pop(stream,None)
        bad=self.missing()
        if bad or action=='stop':
            self.ready=self.armed=False
        elif action=='neutral':
            self.ready=True
            self.armed=False
        elif action=='arm' and self.ready:
            self.armed=True
            self.ready=False
        return ('BLOCK' if bad else 'ARMED' if self.armed else 'READY' if self.ready else 'WAIT'),bad

    def missing(self):
        return sorted(k for k,v in self.limits.items() if k not in self.last or self.now-self.last[k]>v)

def replay(limits,rows):
    g=Gate(limits)
    for row in rows:
        if row['valid'] not in ('0','1'):
            raise ValueError('valid must be 0 or 1')
        state,bad=g.step(int(row['ms']),row['stream'],row['valid']=='1',row['action'])
        yield [row['ms'],state,'|'.join(bad)]

if __name__=='__main__':
    cfg,trace=sys.argv[1:]
    with open(trace,encoding='utf-8-sig',newline='') as f:
        w=csv.writer(sys.stdout,lineterminator='\n')
        w.writerow(['ms','state','missing_or_stale'])
        w.writerows(replay(json.loads(Path(cfg).read_text(encoding='utf-8-sig')),csv.DictReader(f)))
