"""Offline CSV only. Capture TX and RX exactly once, relative t_us, one vehicle per file."""
import csv,struct,sys
from collections import defaultdict,Counter
from can_plan import buses,slotmap,root

def parse(model,b,i,data):
    if len(data)!=8:raise ValueError('dlc')
    if b=='DJI':
        pos,rpm,cur=struct.unpack('>Hhh',data[:6])
        if pos>=8192:raise ValueError('angle')
        return dict(angle=pos,rpm=rpm,current_raw=cur,**({'temperature':data[6]} if model=='M3508' else {'status_raw':data[7]}))
    if b=='DM':
        if data[0]&15!=i:raise ValueError('id')
        return dict(status=data[0]>>4,pos_raw=int.from_bytes(data[1:3],'big'),
                    vel_raw=data[3]*16+(data[4]>>4),torque_raw=(data[4]&15)*256+data[5],
                    mos=data[6],rotor=data[7])
    if data[0] not in (0x9c,0xa1):raise ValueError('opcode')
    return dict(zip(('opcode','temp','iq_raw','velocity_raw','encoder'),struct.unpack('<BbhhH',data)))

def scan(car,rows,duration):
    if duration<=0:raise ValueError('duration')
    nodes={(bus,rx):(m,b,i) for (v,bus),ms in buses.items() if v==car for m,b,i,tx,rx in slotmap(ms)}
    if not nodes:raise ValueError('vehicle')
    count=Counter();errors=Counter();seen=defaultdict(list);last=-1
    for row in rows:
        t,bus,addr=int(row['t_us']),int(row['bus']),int(row['id'],16)
        if not last<=t<duration or t<0 or bus not in (1,2) or not 0<=addr<2048 or row['dir'] not in ('TX','RX'):
            raise ValueError(row)
        last=t;count[bus]+=1
        if row['dir']=='TX':continue
        key=(bus,addr)
        if key not in nodes:errors[bus,hex(addr),'unknown']+=1;continue
        try:parse(*nodes[key],bytes.fromhex(row['data']))
        except ValueError as e:errors[bus,hex(addr),str(e)]+=1;continue
        seen[key].append(t)
    for bus in (1,2):
        print('CAN',bus,'fps',count[bus]*1e6/duration,'135bit %',round(count[bus]*13500/duration,2))
    for k,(m,b,i) in nodes.items():
        times=[0,*seen[k],duration]
        print(k[0],hex(k[1]),m,'valid Hz',round(len(seen[k])*1e6/duration,2),'max silence us',max(y-x for x,y in zip(times,times[1:])))
    print('rejected',dict(errors))
    return count,errors,seen
if __name__=='__main__':
    car,file,duration=sys.argv[1:]
    with open(file,encoding='utf-8-sig') as f:scan(car,csv.DictReader(f),int(duration))
