import io,contextlib
from read_can import parse,scan
from can_plan import buses,slotmap,profiles,budget
for car in ('哨兵','重装'):
    events=[]
    for bus in (1,2):
        nodes=list(slotmap(buses[car,bus]))
        def emit(hz,addr,direction,data):
            for t in range(0,1000000,1000000//hz):
                events.append(dict(t_us=t,bus=bus,id=hex(addr),dir=direction,data=data))
        emit(500,512,'TX','00'*8)
        for m,b,i,tx,rx in nodes:
            data={'DJI':'1FFFFFFE80000000','DM':f'{16+i:02x}123456789abcde','LK':'A11AFEFF01003412'}[b]
            d=parse(m,b,i,bytes.fromhex(data))
            if b=='DJI':assert d['rpm']==-2 and d['angle']==8191
            elif b=='DM':assert d['vel_raw']==0x567 and d['torque_raw']==0x89a
            else:assert d['iq_raw']==-2 and d['encoder']==0x1234
            hz=dict(DJI=500,DM=400,LK=250)[b]
            if b!='DJI':emit(hz,tx,'TX','00'*8)
            emit(hz,rx,'RX',data)
    events.sort(key=lambda x:x['t_us'])
    with contextlib.redirect_stdout(io.StringIO()):
        counts,err,seen=scan(car,events,1000000)
    assert not err and len(seen)==(14 if car=='哨兵' else 11)
    for bus in (1,2):assert counts[bus]==budget(buses[car,bus],*profiles['候选'])[3]
for b,raw in [('LK','8000000000000000'),('DM','1600000000000000'),('DJI','2000000000000000'),('DJI','01')]:
    try:parse('',b,5,bytes.fromhex(raw))
    except ValueError:continue
    raise AssertionError
print('PASS: synthetic traces, raw decoding, rejection and frequency checks')
