"""Offline only. ID reservations include dormant DM modes. All rates are per device."""
from pathlib import Path
from collections import Counter
import csv,itertools
root=Path(__file__).resolve().parent
# model slots, not physical wheel assignments
buses={
 ('哨兵',1): ['M3508']*3+['M2006','J4340P','J4340P','MG4010'],
 ('哨兵',2): ['M3508']*3+['M2006','J4340P','J4340P','MG4010'],
 ('重装',1): ['M3508']*4+['8009P','J4310'],
 ('重装',2): ['M3508']*3+['8009P','J8006']}
profiles={
 '候选':(500,500,400,250,0),
 '候选加500帧每秒':(500,500,400,250,500),
 '仅大疆反馈恢复1k':(1000,500,400,250,0),
 '全部500Hz':(500,500,500,500,0),
 '大疆反馈1k其余500':(1000,500,500,500,0),
 '全1k压力测试':(1000,1000,1000,1000,0),
 '候选加达妙额外500Hz主动反馈':(500,500,400,250,0,500)}
def family(m):
    return 'DJI' if m in ('M3508','M2006') else 'LK' if m=='MG4010' else 'DM'
def slotmap(motors):
    counts=Counter()
    for model in motors:
        brand=family(model)
        counts[brand]+=1
        i=counts[brand]+(4 if brand=='DM' else 0)
        if brand=='DJI':tx,rx=0x200,0x200+i
        elif brand=='LK':tx=rx=0x140+i
        else:tx,rx=i,0x50+i
        yield model,brand,i,tx,rx
def check(slots):
    owners={}; seen=set()
    def reserve(addr,owner):
        if not 0<addr<=0x7ff or addr in owners and owners[addr]!=owner:
            raise ValueError((hex(addr),owner,owners.get(addr)))
        owners[addr]=owner
    for n,(_,b,i,t,r) in enumerate(slots):
        if (b,i) in seen:raise ValueError('duplicate')
        seen.add((b,i))
        if b=='DJI' and not 1<=i<=4:raise ValueError('group 2 not budgeted')
        reserve(t,'DJI-group' if b=='DJI' else n)
        reserve(r,n if b=='LK' else ('rx',n))
        if b=='DM':
            for off in [0x100,0x200,0x300]:reserve(t+off,('reserved',n))
    return owners
def budget(models,feedback,group,dm,lk,extra,active=0):
    c=Counter(map(family,models))
    tx=group*bool(c['DJI'])+dm*c['DM']+lk*c['LK']
    rx=feedback*c['DJI']+(dm+active)*c['DM']+lk*c['LK']
    fps=tx+rx+extra
    return [tx,rx,extra,fps,*[round(fps*k/10000,3) for k in (111,125,135)],700000//135-fps]
def write(name,data):
    with (root/name).open('w',encoding='utf-8-sig',newline='') as f:csv.writer(f).writerows(data)
if __name__=='__main__':
    ids=[['车辆','逻辑总线','型号','协议族','节点号十进制','发送ID或MIT地址','反馈ID','反馈模式','候选反馈Hz','达妙其他模式地址预留']]
    loads=[['车辆','逻辑总线','场景','发送fps','接收fps','额外fps','总fps','无填充%','125位估算%','135位上界%','距70%预算剩余fps']]
    for (car,bus),models in buses.items():
        slots=list(slotmap(models));check(slots)
        for model,b,i,t,r in slots:
            alt=' '.join(f'0x{t+x:03X}' for x in (256,512,768)) if b=='DM' else ''
            ids.append([car,bus,model,b,i,f'0x{t:03X}',f'0x{r:03X}','周期' if b=='DJI' else '假设一问一答',dict(DJI=500,DM=400,LK=250)[b],alt])
        for key,rates in profiles.items():
            loads.append([car,bus,key,*budget(models,*rates)])
    write('候选节点表.csv',ids);write('负载评估.csv',loads)
    assert len(ids)==26
    for bad in [[('J','DM',1,1,81),('M','DJI',1,512,513)],[('J','DM',5,5,85),('J','DM',6,6,85)],[('M','DJI',1,512,513)]*2]:
        try:check(bad)
        except ValueError:continue
        raise AssertionError('collision missed')
    assert [budget(m,*profiles['候选'])[3] for m in buses.values()]==[4600,4600,4100,3600]
    print('PASS: 25 nodes, 4 buses, 28 load cases, 3 collision regressions')
