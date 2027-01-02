import sys, os, json, subprocess, threading, urllib.request, time, unittest
from pathlib import Path
root=Path(__file__).resolve().parents[1]
os.chdir(root)
sys.path.insert(0,str(root/'jetson'))
import bridge
Path('build').mkdir(exist_ok=True)
subprocess.run(['gcc','-std=c11','-Wall','-Wextra','-Werror','-Ifirmware','tests/fixture.c','firmware/report.c','-o','build/fixture.exe'],check=True)
stream=subprocess.check_output(['build/fixture.exe'])
class Test(unittest.TestCase):
    def test_roundtrip(self):
        a,b=bridge.Parser().feed(stream)
        self.assertEqual([a['seq'],b['seq']],[65535,0])
        self.assertEqual([n['age'] for n in a['nodes']],[10,3])
        self.assertEqual(a['nodes'][1]['data'],'00 01 02')
        self.assertEqual(a['lost'],[0,1])
        self.assertEqual(b['lost'],[2,1])
        self.assertEqual(len(b['nodes']),24)
        self.assertEqual(b['nodes'][0]['age'],65535)

    def test_bmi(self):
        import binascii
        a,b=bridge.Parser().feed(stream)
        self.assertEqual(a['imu']['axes'],[round(3*9.80665,4),0,0,-1000,0,0])
        self.assertFalse(b['imu']['valid'])
        old=bytearray(stream[:66])
        old[2]=1
        old[4]=68
        old+=binascii.crc_hqx(old,65535).to_bytes(2,'little')
        self.assertIsNone(next(bridge.Parser().feed(old))['imu'])
        subprocess.run(['gcc','-std=c11','-Wall','-Wextra','-Werror','-Ifirmware',
                        'tests/sensor.c','firmware/imu.c','-o','build/sensor.exe'],check=True)
        subprocess.run(['build/sensor.exe'],check=True)

    def test_map(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'devices.json'
            for raw in ['{"1:900":"A"}','{"1:001":"a","1:001":"b"}',
                        '{"2:123":{"name":"a","timeout_ms":0}}']:
                path.write_text(raw)
                with self.assertRaises(ValueError):bridge.load_map(path)
            path.write_text('{"1:002":{"name":"A","timeout_ms":300},"2:002":"B"}')
            self.assertEqual(bridge.load_map(path)[1],{'1:002':300,'2:002':20})

    def test_stats(self):
        s=bridge.Store('demo',{})
        for t in [65535,65536,65539,65539]:s.update(bridge.demo(t))
        q=s.read()['quality']
        self.assertEqual((q['duplicates'],q['missing'],q['max_gap']),(1,2,300))
        self.assertIsNone(s.read()['trends'][-2])
        self.assertEqual(len(s.read()['trends'][-1]),7)
        s.update(bridge.demo(1))
        self.assertEqual(s.read()['quality']['resets'],1)
        self.assertEqual(len(s.read()['trends']),1)

    def test_resync(self):
        p=bridge.Parser()
        frames=[]
        for x in b'junkRM\x01\xff\x00\x00'+stream[:67]+b'ZZZ'+stream:
            frames.extend(p.feed(bytes([x])))
        self.assertEqual(len(frames),2)
        self.assertGreaterEqual(p.bad,2)

    def test_timeout(self):
        s=bridge.Store('demo',{})
        self.assertFalse(s.read()['online'])
        s.update(bridge.demo(1))
        s.at-=1
        self.assertFalse(s.read()['online'])
        s.update(bridge.demo(2))
        self.assertTrue(s.read()['online'])
        self.assertEqual(s.read()['history'][-1],[1000,1000])
        self.assertGreater(bridge.demo(93)['nodes'][2]['age'],20)

    def test_serial_and_record(self):
        import tempfile
        from unittest.mock import patch
        import serial
        with tempfile.TemporaryFile(mode='w+',encoding='utf8') as log:
            s=bridge.Store('live',{},log)
            with patch.object(serial,'Serial') as mock:
                port=mock.return_value.__enter__.return_value
                port.in_waiting=7
                port.read.side_effect=[stream[:7],stream[7:],StopIteration()]
                with self.assertRaises(StopIteration):
                    bridge.serial_loop('test',s)
                port.write.assert_not_called()
            log.seek(0)
            self.assertEqual([json.loads(line)['seq'] for line in log],[65535,0])
            self.assertEqual(s.read()['frame']['seq'],0)

    def test_http(self):
        s=bridge.Store('live',{})
        s.update(next(bridge.Parser().feed(stream)))
        srv=bridge.serve(s,0)
        threading.Thread(target=srv.serve_forever,daemon=True).start()
        try:
            url='http://127.0.0.1:'+str(srv.server_port)
            client=urllib.request.build_opener(urllib.request.ProxyHandler({}))
            self.assertIn('哨兵',client.open(url).read().decode())
            self.assertEqual(json.load(client.open(url+'/api/status'))['frame']['rx'],[1,2])
            with self.assertRaises(urllib.error.HTTPError):
                client.open(url+'/api/status',data=b'write')
        finally:
            srv.shutdown()
            srv.server_close()
if __name__=='__main__':unittest.main(verbosity=2)
