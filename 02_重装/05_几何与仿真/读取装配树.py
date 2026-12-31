import re,pathlib,collections
base=pathlib.Path(__file__).resolve().parent
for f in (base.parent/'01_战队模型').iterdir():
 if f.suffix.lower() not in {'.step','.stp'}:continue
 b=f.read_bytes()
 n={};link={};g=collections.defaultdict(collections.Counter)
 for i,t,s in re.findall(rb'#(\d+)\s*=\s*(PRODUCT(?:_DEFINITION(?:_FORMATION(?:_WITH_SPECIFIED_SOURCE)?)?)?|NEXT_ASSEMBLY_USAGE_OCCURRENCE)\s*\(([^;]+)\)\s*;',b):
  s=s.replace(b'\r',b'').replace(b'\n',b'')
  r=re.findall(rb'#(\d+)',s)
  if t==b'PRODUCT':
   x=s.split(b"'")[1].decode('gb18030','replace')
   n[i]=re.sub(r'\\X2\\([a-fA-F0-9]+)\\X0\\',lambda m:bytes.fromhex(m[1]).decode('utf-16be'),x)
  elif t.startswith(b'NEXT'):g[r[-2]][r[-1]]+=1
  else:link[i]=r[0]
 roots=set(g)-{j for a in g.values() for j in a}
 print(f,len(n),roots)
 out=[]
 def walk(i,d,k,num):
  name=n[link[link[i]]]
  out.append('  '*d+f'{k} × {name}  [合计 {num}]')
  for j,c in g.get(i,{}).items():walk(j,d+1,c,num*c)
 for i in sorted(roots):walk(i,0,1,1)
 (base/(f.stem+'-装配树.txt')).write_text('\n'.join(out),encoding='utf-8-sig')
