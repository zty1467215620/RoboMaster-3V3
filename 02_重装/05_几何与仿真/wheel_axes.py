"""Summarize wheel features in STEP coordinates. No vehicle frame assumption."""
import csv,collections
from pathlib import Path
root=Path(__file__).resolve().parent
def read(name):
    with (root/name).open(encoding='utf-8-sig') as f:return list(csv.DictReader(f))
circles=read('重装圆特征.csv')
parts=read('重装顶点范围.csv')
out=[]
for label,key,vert,side in [('A','HEXROLL','HEXROLL',-1),('B','HEXROLL','HEXROLL',1),('C','全向轮外板','全向轮26英雄',-1),('D','麦克纳姆轮-右旋','麦克纳姆轮-右旋',1)]:
    chosen=[r for r in circles if key in r['path'] and abs(float(r['nz']))==1 and (float(r['z'])+455)*side>0]
    counts=collections.Counter((round(float(r['x']),2),round(float(r['y']),2)) for r in chosen)
    (x,y),n=counts.most_common(1)[0]
    assert n>=20
    zs=[float(r['z']) for r in chosen if abs(float(r['x'])-x)<0.02 and abs(float(r['y'])-y)<0.02]
    mid=(min(zs)+max(zs))/2
    ymin=min(float(r['ymin']) for r in parts if vert in r['path'] and (float(r['zmin'])+455)*side>0)
    out.append([label,key,x,y,round(mid,2),round(ymin,2),n])
with (root/'重装轮位.csv').open('w',encoding='utf-8-sig',newline='') as f:
    w=csv.writer(f)
    w.writerow(['代号','名称片段','轴心X','轴心Y','特征Z中点','组件顶点最低Y','同轴圆计数'])
    w.writerows(out)
for row in out:print(row)
