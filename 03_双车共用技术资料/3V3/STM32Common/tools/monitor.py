"""Read-only queries for the dedicated binary debug UART. No motor commands."""
from pathlib import Path
import sys,struct,binascii,argparse,json,time
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'build/serial_lib'))
import serial
models=['M3508','M2006','J4340P','MG4010','8009P','J4310','J8006']
states=['LOCKED','WAIT_NEUTRAL','READY','PERMITTED']
faults='CONFIG NO_RC ESTOP CAN_ERROR STALE BAD_FRAME MOTOR_ERROR LOOP_GAP STOP LINK_CHANGE'.split()
def names(value):
    return [s for k,s in enumerate(faults) if value&(1<<k)]
def crc(data):
    return struct.pack('<H',binascii.crc_hqx(data,0xffff))
def request(op,idx,seq):
    h=bytes([165,op,idx,seq%256])
    return h+crc(h)
def unpack(pkt,q):
    if len(pkt)!=40 or pkt[0]!=90 or pkt[1:4]!=q[1:4] or crc(pkt[:-2])!=pkt[-2:]:
        raise ValueError('bad reply, sequence or CRC')
    op,idx=pkt[1:3]
    def word(i):return int.from_bytes(pkt[i:i+4],'little')
    x=dict(ms=word(4),index=idx)
    if op==1:
        x.update(count=pkt[8],state=states[pkt[9]],faults=names(word(10)),mask=hex(word(14)),
                 events=word(18),bad_queries=word(22),source=pkt[26],permit=bool(pkt[27]),
                 bus_fault=pkt[28],stop=bool(pkt[29]))
    elif op==2:
        angle,speed,effort=struct.unpack_from('<Hhh',pkt,28)
        x.update(model=models[pkt[8]],bus=pkt[9],rx=hex(int.from_bytes(pkt[10:12],'little')),
                 age_ms=None if word(12)==0xffffffff else word(12),good=word(16),bad=word(20),
                 gap_ms=word(24),angle=angle,speed_raw=speed,effort_raw=effort,
                 status=pkt[34],temp_raw=pkt[35],aux=pkt[36],invalid=bool(pkt[37]))
    elif op==3:x.update(at=word(8),faults=names(word(12)),mask=hex(word(16)),state=states[pkt[20]])
    elif op==4:x.update(bus=idx+1,rx_total=word(8),unknown=word(12),error_events=word(16))
    else:raise ValueError('unsupported operation')
    return x
def snapshot(exchange):
    status=exchange(1,0)
    if status['count']>14:raise ValueError('profile mismatch')
    return dict(status=status,buses=[exchange(4,i) for i in range(2)],
                devices=[exchange(2,i) for i in range(status['count'])],
                recent=[exchange(3,i) for i in range(min(status['events'],16))])
def live(port,baud,repeat):
    with serial.Serial(port,baud,timeout=.4,write_timeout=.4) as link:
        seq=0
        def exchange(op,i):
            nonlocal seq
            seq+=1
            q=request(op,i,seq)
            link.write(q)
            return unpack(link.read(40),q)
        for _ in range(repeat):
            print(json.dumps(snapshot(exchange),ensure_ascii=False),flush=True)
            if repeat>1:time.sleep(.25)
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--port',required=True)
    p.add_argument('--baud',type=int,default=115200)
    p.add_argument('--repeat',type=int,default=1)
    live(**vars(p.parse_args()))
