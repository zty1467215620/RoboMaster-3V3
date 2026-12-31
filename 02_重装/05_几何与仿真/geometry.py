"""Extract placed circular features from the team's SolidWorks AP214 hero export."""
from pathlib import Path
import re, numpy as np, csv, collections
root=Path(__file__).resolve().parent
b=(root.parent/'01_战队模型/重装 无云台.stp').read_bytes().replace(b'\r',b'').replace(b'\n',b'')
assert b'SI_UNIT(.MILLI.,.METRE.)' in b
offset={int(m[1]):m.end() for m in re.finditer(rb'#(\d+)=',b)}
def entity(i):
    a=offset[i]
    return b[a:b.index(b';',a)]
def refs(i):
    return list(map(int,re.findall(rb'#(\d+)',entity(i))))
def vector(i):
    return np.fromstring(entity(i).split(b'(')[-1].split(b')')[0],sep=',')
def pose(i):
    p,z,x=map(vector,refs(i))
    M=np.eye(4)
    M[:3,:3]=np.column_stack([x,np.cross(z,x),z])
    M[:3,3]=p
    assert np.allclose(M[:3,:3].T@M[:3,:3],np.eye(3),atol=1e-6)
    return M
def name(i):
    s=entity(i).split(b"'")[1].decode('gb18030','replace')
    return re.sub(r'\\X2\\([a-fA-F0-9]+)\\X0\\',lambda m:bytes.fromhex(m[1]).decode('utf-16be'),s).replace('Future战队开源.','').removesuffix('-None')
def find(tag):
    return [int(x) for x in re.findall(rb'#(\d+)='+tag,b)]
children=collections.defaultdict(list)
parts=set()
for i in find(b'CONTEXT_DEPENDENT_SHAPE_REPRESENTATION'):
    child,parent,transform=refs(refs(i)[0])
    a,c=refs(transform)
    children[parent].append((child,pose(c)@np.linalg.inv(pose(a))))
    parts.add(child)
top,=set(children)-parts
brep=dict(refs(i) for i in find(b'SHAPE_REPRESENTATION_RELATIONSHIP'))
from functools import cache
@cache
def features(i):
    todo=[brep[i]]
    seen=set()
    result=[]
    points=[]
    while todo:
        k=todo.pop()
        if k in seen:continue
        seen.add(k)
        e=entity(k)
        if e.startswith(b'VERTEX_POINT('):
            points.append(vector(refs(k)[0]))
        elif e.startswith(b'CIRCLE('):
            r=float(e.rsplit(b',',1)[1][:-1])
            if r>=10:result.append((r,k,pose(refs(k)[0])))
        elif not e.startswith((b'AXIS',b'CARTESIAN',b'DIRECTION',b'B_SPLINE',b'VERTEX')):
            todo.extend(refs(k))
    return result,np.array(points)
limits=[]
def walk(i,T,path):
    path=path+'/'+name(i)
    if i in brep:
        circles,points=features(i)
        if len(points):
            p=points@T[:3,:3].T+T[:3,3]
            limits.append([path,len(p),*p.min(0).round(4),*p.max(0).round(4)])
        for r,k,C in circles:
            W=T@C
            yield [path,k,round(r,4),*np.round(W[:3,3],4),*np.round(W[:3,2],5)]
    for child,M in children.get(i,[]):yield from walk(child,T@M,path)
rows=list(walk(top,np.eye(4),''))
with (root/'重装圆特征.csv').open('w',encoding='utf-8-sig',newline='') as f:
    w=csv.writer(f)
    w.writerow(['path','circle','radius_mm','x','y','z','nx','ny','nz'])
    w.writerows(rows)
with (root/'重装顶点范围.csv').open('w',encoding='utf-8-sig',newline='') as f:
    w=csv.writer(f)
    w.writerow(['path','vertices','xmin','ymin','zmin','xmax','ymax','zmax'])
    w.writerows(limits)
print(len(rows),len(limits))
