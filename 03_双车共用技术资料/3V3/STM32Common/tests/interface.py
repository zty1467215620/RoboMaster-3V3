import sys,subprocess,json
from pathlib import Path
sys.path.insert(0,'tools')
from monitor import serial,request,unpack,snapshot,root
from collections import deque
import csv
with open(root.parent/'CAN/候选节点表.csv',encoding='utf-8-sig') as f:plan=list(csv.reader(f))[1:]
for profile,count in [('sentry',14),('heavy',11)]:
    queries=[request(op,i,n) for n,(op,i) in enumerate([(1,0),(4,0),(4,1)]+[(2,i) for i in range(count)]+[(3,i) for i in range(4)])]
    stream=b'garbage'+request(1,0,6)[:-1]+b'X'+request(99,0,0)+request(2,99,9)+b''.join(queries)
    (root/'build/query.bin').write_bytes(stream)
    subprocess.run([str(root/'build/test.exe'),profile],check=True,stdout=subprocess.DEVNULL)
    reply=(root/'build/reply.bin').read_bytes()
    assert len(reply)==40*len(queries)
    with serial.serial_for_url('loop://',timeout=.2) as link:
        link.write(reply)
        q=deque(queries)
        def x(op,i):
            h=q.popleft()
            assert h[1:3]==bytes([op,i])
            return unpack(link.read(40),h)
        snap=snapshot(x)
        assert not q
    assert snap['status']['bad_queries']==3 and snap['status']['permit']
    assert len(snap['devices'])==count
    for a,b in zip(snap['devices'],plan[:14] if count==14 else plan[14:],strict=True):
        assert a['model']==b[2] and a['bus']==int(b[1]) and int(a['rx'],16)==int(b[6],16)
    assert snap['devices'][0]['speed_raw']==-2
    for resp in [reply[:39],reply[:38]+b'XX',reply[40:80]]:
        try:unpack(resp,queries[0])
        except ValueError:continue
        raise AssertionError
    (root/'build'/f'{profile}-demo.json').write_text(json.dumps(snap,indent=2))
    print('PASS: UART loopback + C encoder + Python reader',profile)
