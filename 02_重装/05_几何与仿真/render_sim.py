from pathlib import Path
import csv,json
base=Path(__file__).resolve().parent
def read(file):
    with (base/file).open(encoding='utf-8-sig') as f:return list(csv.reader(f))[1:]
scan=read('重装接地扫描.csv')
series={}
for label,*data in read('重装轨迹.csv'):
    series.setdefault(label,[]).append([round(float(x),6) for x in data])
assert len(scan)==88 and all(len(v)==800 for v in series.values())
html="""<!doctype html><html lang="zh"><meta charset=utf-8><title>重装 · 底盘运动学</title>
<style>
body{margin:3% auto;max-width:1000px;padding:0 20px;font:16px/1.6 system-ui;color:#142c3c;background:#f5f6f1}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(340px,1fr));gap:20px}
section{background:white;border:1px solid #d8ddd9;padding:20px;border-radius:14px}select,input{font:inherit;accent-color:#006e64}
select{padding:5px}input,svg{width:100%}h1,h2{line-height:1.25}h2{margin:0 0 18px}b{color:#006e64}small{color:#49626a}output{font-variant-numeric:tabular-nums}p{margin:10px 0}
</style><header><b>ROBOMASTER　/　3V3　/　离线研究</b><h1>重装底盘混合轮组</h1>
<p>模型坐标投影 · 无滑动假设 · 未标定。两侧面板分别计算，左侧选择不改变右侧轨迹。</p></header>
<main><section><h2>接地约束</h2><p>A / B / D 滚子斜率 <select id="signs"></select></p>
<p>接地组合 <select id="contact"></select></p><svg viewBox="0 0 400 260" id="layout"></svg>
<output id="rank"></output><p id="note"></p>
<small>图中向右为车体假设 +X，向上为 −Z，C 为全向轮。灰色代表悬空。秩为 3 表示理想轮速可唯一解算平面速度，条件数高时对误差更敏感。</small></section>
<section><h2>8 秒轮速误差回放</h2><select id="mode"></select>
<svg viewBox="0 0 410 310" id="plot"></svg><input id="tick" type=range min=1 max=800 value=800>
<output id="err"></output><p><b>青色为参考轨迹</b>　橙色为轮速反推轨迹</p>
<small>四轮接地，A/B/C/D 斜率固定为 +1/−1/0/+1。每 2 秒依次执行纵移、横移、旋转、混合运动。图形按场景等比例缩放，数值为理想模型估计，不能预测实车打滑和载荷下的位移。</small></section></main>
<script>
const scan=SCAN, data=DATA, el=id=>document.getElementById(id)
function options(id,vals){for(let s of new Set(vals))el(id).add(new Option(s,s))}
options('signs',scan.map(r=>[r[0],r[1],r[3]].join(' / ')));options('contact',scan.map(r=>r[4]));options('mode',Object.keys(data))
el('signs').value='1 / -1 / 1';el('mode').selectedIndex=1
function update(){
let r=scan.find(v=>[v[0],v[1],v[3]].join(' / ')==el('signs').value&&v[4]==el('contact').value)
el('layout').innerHTML='<path d="M65 28H335V232H65Z" fill="#f3f6f4" stroke="#a8b7b5"/>'+[... 'ABCD'].map((k,i)=>{
let x=[65,65,335,335][i],y=[29,230,27,232][i],c=r[4].includes(k)?'#006e64':'#bdc7c4'
return '<g transform="translate('+x+' '+y+')"><rect x="-34" y="-16" width="68" height="32" rx="7" fill="'+c+'"/><text x="-23" y="6" fill="white">'+k+'</text><path stroke="white" stroke-width="3" d="M4 '+(10*r[i])+'L24 '+(-10*r[i])+'"/></g>'}).join('')
el('rank').textContent='秩 '+r[5]+' / 3　条件数 '+r[6]
el('note').textContent=r[5]==3?'若轮速误差向量范数为 0.01 m/s，归一化速度误差上界为 '+r[7]+' m/s。':'不能凭这些轮速唯一反推平面运动。'
let a=data[el('mode').value],n=+el('tick').value,t=a[n-1]
let X=[0,...a.flatMap(v=>[v[1],v[4]])],Y=[0,...a.flatMap(v=>[v[2],v[5]])],l=Math.min(...X),b=Math.min(...Y),s=Math.min(360/(Math.max(...X)-l),260/(Math.max(...Y)-b))
el('plot').innerHTML=[1,4].map((j,i)=>{let x=v=>25+(v[j]-l)*s,y=v=>285-(v[j+1]-b)*s,c=i?'#d56a2c':'#006e64'
return '<polyline fill="none" stroke="'+c+'" stroke-width="3" points="'+a.slice(0,n).map(v=>x(v)+','+y(v)).join(' ')+'"/><circle r="5" fill="'+c+'" cx="'+x(t)+'" cy="'+y(t)+'"/>'}).join('')
el('err').textContent=t[0].toFixed(2)+' s　位置差 '+(100*Math.hypot(t[4]-t[1],t[5]-t[2])).toFixed(2)+' cm　累计偏航差 '+((t[6]-t[3])*180/Math.PI).toFixed(2)+'°'
}document.oninput=update;update()
</script></html>"""
(base/'重装仿真.html').write_text(html.replace('SCAN',json.dumps(scan)).replace('DATA',json.dumps(series)),encoding='utf8')
