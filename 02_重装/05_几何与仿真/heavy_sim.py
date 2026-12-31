"""Ideal planar rolling study. No geometry here is an approved motor calibration."""
import csv,itertools
from pathlib import Path
import numpy as np
root=Path(__file__).resolve().parent
with (root/'重装轮位.csv').open(encoding='utf-8-sig') as file:
    rows=list(csv.reader(file))[1:]
assert [r[0] for r in rows]==list('ABCD')
# Body x = STEP X, body y = -STEP Z; up = STEP Y.
xy=np.array([[float(r[2]),-float(r[4])] for r in rows])*0.001
xy-=xy.mean(0)
L=np.sqrt(np.mean(np.sum(xy**2,axis=1)))
def matrix(slopes):
    return np.array([[1,s,(x*s-y)/L] for (x,y),s in zip(xy,slopes)])
def integrate(p,v,dt):
    a=p[2]+v[2]*dt/2
    c,s=np.cos(a),np.sin(a)
    return p+dt*np.array([c*v[0]-s*v[1],s*v[0]+c*v[1],v[2]])
def solve(J,speed):
    return np.linalg.lstsq(J,speed,rcond=None)[0]/[1,1,L]
def run():
    with (root/'重装接地扫描.csv').open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.writer(f)
        w.writerow(['A斜率','B斜率','C斜率','D斜率','接地轮','秩','无量纲条件数','1cm每秒轮速误差向量的最坏放大上界_mps'])
        for a,b,d in itertools.product([-1,1],repeat=3):
            J=matrix([a,b,0,d])
            for n in [4,3,2]:
                for subset in itertools.combinations(range(4),n):
                    M=J[list(subset)]
                    rank=np.linalg.matrix_rank(M)
                    w.writerow([a,b,0,d,''.join('ABCD'[i] for i in subset),rank,
                        round(np.linalg.cond(M),4) if rank==3 else '欠约束',
                        round(.01/np.linalg.svd(M,compute_uv=False)[-1],5) if rank==3 else '无界'])
    # Reference hypothesis only. Integrate independent reconstructed twists with fixed biases.
    J=matrix([1,-1,0,1])
    assert np.linalg.matrix_rank(J)==3
    variants={'理想':np.ones(4),'A偏高5%':np.array([1.05,1,1,1]),'D方向反接':np.array([1,1,1,-1])}
    with (root/'重装轨迹.csv').open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.writer(f)
        w.writerow(['场景','时间_s','参考X_m','参考Y_m','参考偏航_rad','估算X_m','估算Y_m','估算偏航_rad','轮速残差_mps'])
        for label,bias in variants.items():
            ref=np.zeros(3);p=ref.copy()
            for i in range(800):
                v=np.array([[.25,0,0],[0,.25,0],[0,0,.5],[.15,.1,-.25]][i//200])
                u=J@(v*[1,1,L])*bias
                rec=solve(J,u)
                err=np.linalg.norm(J@(rec*[1,1,L])-u)
                ref=integrate(ref,v,.01);p=integrate(p,rec,.01)
                w.writerow([label,(i+1)/100,*ref,*p,err])
            print(label,'position error m',round(np.linalg.norm(p[:2]-ref[:2]),6),'yaw error deg',round(np.degrees(p[2]-ref[2]),5))
            if label=='理想':np.testing.assert_allclose(p,ref,atol=1e-9)
    # Independent checks, including deliberate loss of observability.
    np.testing.assert_allclose(J@[1,0,0],np.ones(4))
    np.testing.assert_allclose(J@[0,1,0],[1,-1,0,1])
    for x in xy:
        v=[x[1],-x[0],L]
        assert abs(J[np.argmin(np.linalg.norm(xy-x,axis=1))]@v)<1e-10
    assert np.linalg.matrix_rank(J[:2])<3
if __name__=='__main__':run()
