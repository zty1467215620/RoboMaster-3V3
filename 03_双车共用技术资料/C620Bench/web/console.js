'use strict';
const $=key=>document.querySelector('[data-'+key+']');
const all=key=>Array.from(document.querySelectorAll('[data-'+key+']'));
const zero=()=>[0,0,0,0], keys=new Set(), sticks={translate:null,yaw:null};
const reasons=['','手动停止','反馈异常','超速','指令超时','串口错误','CAN 故障','电机离线'];
let gainFrame=null, pendingGain=null;
let link=null, connecting=false, sample=null, extension=null, lastAt=-Infinity;
let armOffer=0, pendingSince=0, active=false, view='drive', notice='未连接';
let historyRows=[], frozen=null, metric='rpm', run=null, records=[], selected=null;
function persist(){
  localStorage.setItem('c620.runs.1',JSON.stringify(records));
}
try{
  records=JSON.parse(localStorage.getItem('c620.runs.1')||'[]');
  for(const r of records) if(r.result==='记录中') r.result='中断 · 页面关闭';
  selected=records[0];persist();
}catch{notice='本地存储不可用';}
function resetInput(){
  keys.clear();
  for(const el of all('stick')){
    sticks[el.dataset.stick]=null;
    el.lastElementChild.style.left='50%';el.lastElementChild.style.top='50%';
  }
}
function valid(el){return el.value!==''&&el.checkValidity();}
function driveTargets(){
  const v=(a,b)=>Number(keys.has(a))-Number(keys.has(b));
  const p=sticks.translate,q=sticks.yaw,limit=+$('speed').value;
  return BenchProtocol.mix((p?p.y:v('w','s'))*limit,(p?-p.x:v('a','d'))*+$('lateral').value,
    (q?-q.x:v('q','e'))*+$('turn').value,limit,+$('drive-mode').value);
}
function fresh(){return !!link&&!!sample&&performance.now()-lastAt<150;}
function render(){
  updateGains();
  const ready=!pendingGain&&fresh()&&sample.ready&&sample.mask===15&&!sample.armed&&!active&&!armOffer&&!run&&!!sample.offer;
  $('enable').disabled=!ready||!valid($('lateral'))||!valid($('turn'));
  $('start').disabled=!ready;
  const feedback=fresh()?(sample.armed?'C 板已使能':'C 板未使能'):'';
  $('state').textContent=[notice,feedback].filter(Boolean).join(' · ');
  $('port').textContent=connecting?'正在连接…':link?'断开串口':'连接串口';
  $('connect').disabled=connecting;
  for(const el of [...all('target'),...['preset','baseline','hold','notes','save','tolerance'].map($)])el.disabled=!!run;
  for(const el of ['drive-mode','speed','lateral','turn'].map($))el.disabled=active||!!armOffer;
  $('test-state').textContent=run?.phase||'待开始';
  for(let i=0;i<4;i++){
    const online=fresh()&&!!(sample.mask&(1<<i));
    const card=$('motors').children[i], text=(k,s)=>card.querySelector('.'+k).textContent=s;
    text('rm-online',online?'在线':link?'无新反馈':'未连接');
    text('actual',online?sample.rpm[i]:'—');text('target',online?sample.target[i]:'—');
    text('current',online?sample.current?.[i]??'—':'—');text('temp',online?sample.temp?.[i]??'—':'—');
  }
}
function plot(){
  const sel=$('series').value,ids=sel==='all'?[0,1,2,3]:[+sel];
  $('chart').innerHTML=Reports.chart(frozen??historyRows,ids,metric,10000);
  $('legend').textContent=ids.map(i=>['蓝','橙','绿','紫'][i]+' · '+Reports.names[i]).join('　')+
    (metric==='rpm'?'　虚线目标 / 实线实测（转子 rpm）':'　反馈电流 raw');
}
function endRun(result){
  if(!run)return;
  run.result=result;selected=run;run=null;
  try{persist();}catch{notice='本地保存失败，可立即导出报告';}
  showReport();
}
function send(op,targets=zero(),offer=0){
  const l=link;if(!l)return false;
  if(l.busy){
    if(op===3)l.stopPending=true;
    return false;
  }
  l.busy=true;
  l.writer.write(BenchProtocol.command(op,targets,offer)).catch(()=>{if(link===l)disconnect('串口写入失败');}).finally(()=>{
    l.busy=false;if(link===l&&l.stopPending){l.stopPending=false;send(3);}
  });
  return true;
}
function stop(why){
  pendingGain=null;active=false;armOffer=0;resetInput();notice=why;
  if(run)endRun('中断 · '+why);
  if(link)send(3);
  render();
}
async function disconnect(why){
  const l=link;if(!l||l.closing)return;
  l.closing=true;stop(why);link=null;sample=null;extension=null;render();
  try{await l.reader.cancel();await l.done;}catch{}
  try{await l.writer.close();}catch{}
  l.writer.releaseLock();
  try{await l.port.close();}catch{}
}
async function connect(){
  if(link){await disconnect('已断开');return;}
  if(!navigator.serial){notice='请使用桌面 Edge 或 Chrome 打开本地页面';render();return;}
  connecting=true;render();let port;
  try{
    port=await navigator.serial.requestPort();
    await port.open({baudRate:115200,dataBits:8,stopBits:1,parity:'none',flowControl:'none'});
    const l={port,reader:port.readable.getReader(),writer:port.writable.getWriter()};
    link=l;historyRows=[];frozen=null;sample=null;extension=null;lastAt=-Infinity;notice='等待有效遥测';send(3);
    const decode=BenchProtocol.decode();
    l.done=(async()=>{
      try{while(link===l){
        const {done,value}=await l.reader.read();if(done||link!==l)break;
        const frames=decode(value);
        const newest=frames.findLastIndex(f=>f.type===33);
        for(const [idx,f] of frames.entries()){
          if(f.type===35){gainFrame=f;continue;}
          if(f.type===34){extension=f;continue;}
          onSample(f,idx===newest);
        }
      }}catch{}finally{l.reader.releaseLock();if(link===l)queueMicrotask(()=>disconnect('串口已断开'));}
    })();
  }catch(e){notice=e.name==='NotFoundError'?'未选择串口':'串口连接失败 · '+e.message;}
  finally{connecting=false;render();}
}
function arm(){
  if(!fresh()||!sample.ready||sample.mask!==15||sample.armed||!sample.offer||!document.hasFocus()||document.hidden)return false;
  resetInput();
  if(!send(1,zero(),sample.offer))return false;
  armOffer=sample.offer;pendingSince=performance.now();notice='等待 C 板确认使能';render();return true;
}
function stepTest(s){
  const r=run;
  if(r.phase==='等待使能'&&active){r.phase='基线';r.begin=s.t;}
  if(r.phase==='基线'&&s.t-r.begin>=r.base){r.phase='等待目标';r.request=s.t;}
  if(r.phase==='等待目标'){
    if(s.target.every((n,i)=>n===r.targets[i])){r.onset=s.t;r.phase='保持';}
    else if(s.t-r.request>250){stop('目标回显超时');return zero();}
  }
  if(r.phase==='保持'&&s.t-r.onset>=r.hold){r.phase='等待停机';active=false;send(3);r.stopAt=s.t;}
  if(r.phase==='等待停机'){
    if(!s.armed){r.phase='滑停';r.off=s.t;}
    else if(s.t-r.stopAt>250){stop('解除使能未确认');return zero();}
  }
  const {gains, ...reading}=s;
  r.rows.push({...reading,phase:r.phase});
  if(r.phase==='滑停'&&s.t-r.off>=1000){endRun('完成');notice='测试完成 · 已解除使能';}
  else if(r.rows.length%10===0){try{persist();}catch{stop('本地记录空间不足');}}
  return ['等待目标','保持'].includes(r.phase)?r.targets:zero();
}
function onSample(f,newest){
  const now=performance.now(),ext=extension?.offer===f.offer?extension:null;extension=null;
  const prev=sample, delta=ext&&prev?.tick!=null?(ext.tick-prev.tick)>>>0:null;
  const gap=!!prev&&(now-lastAt>=125||(delta!=null&&(delta>=125||ext.seq!==((prev.seq+1)>>>0))));
  if((active||armOffer||run)&&prev&&(now-lastAt>=150||!!ext!==(prev.tick!=null)||delta!=null&&delta>=150)){
    stop('遥测中断');
  }
  const t=prev?prev.t+(delta!=null&&delta<60000?delta:Math.max(0,now-lastAt)):0;
  sample={...ext,...f,t,gap,gains:gainFrame?.offer===f.offer?gainFrame.gains:null};
  gainFrame=null;lastAt=now;
  historyRows.push(sample);while(historyRows.length&&historyRows[0].t<t-10000)historyRows.shift();
  if(armOffer&&f.armed&&f.ack===armOffer){active=true;armOffer=0;}
  if(armOffer&&now-pendingSince>=200)stop('使能未获确认');
  if(active&&(!f.armed||f.mask!==15))stop(reasons[ext?.reason]||'C 板已解除使能');
  if(run&&f.mask!==15)stop('电机离线');
  if(ext?.reason && prev?.reason!==ext.reason && !active && !run && ext.reason!==1)notice=reasons[ext.reason]||'固件保护停机';
  const targets=run?stepTest(sample):active?driveTargets():zero();
  if(newest&&active&&f.offer)send(2,targets,f.offer);
  if(!armOffer){
    if(active)notice=run?'定值测试 · '+run.phase:'已使能';
    else if(f.armed){notice='等待解除使能确认';if(newest)send(3);}
    else if(!run&&(!prev||['等待有效遥测','已使能','四路在线 · 待使能','等待电机就绪','等待解除使能确认','遥测已过期'].includes(notice)))
      notice=f.ready?'四路在线 · 待使能':'等待电机就绪';
  }
}
function showReport(){
  const h=$('history');h.replaceChildren(...records.map((r,i)=>new Option(r.date+' · '+r.result,i)));
  if(selected)h.value=records.indexOf(selected);
  $('report-note').textContent=selected?Reports.summary(selected):'暂无测试记录';
  $('comparison').textContent=Reports.compare(selected,records);
  $('report-body').innerHTML=selected?Reports.table(selected):'';
  $('report-chart').innerHTML=selected?Reports.chart(selected.rows,[0,1,2,3],'rpm'):'';
  all('export').forEach(el=>el.disabled=!selected);
}
function startTest(){
  const fields=[...all('target'),$('baseline'),$('hold')];
  if(fields.some(el=>!valid(el))||!$('tolerance').checkValidity()){notice='请检查测试参数范围';render();return;}
  const targets=all('target').map(el=>+el.value);
  if(!targets.some(Boolean)){notice='至少设置一路非零目标';render();return;}
  const r={gains:sample?.gains,date:new Date().toLocaleString(),notes:$('notes').value,targets,base:+$('baseline').value*1000,hold:+$('hold').value*1000,
    tolerance:$('tolerance').value===''?null:+$('tolerance').value,clock:sample?.tick!=null?'C 板时钟':'主机接收时钟（基础固件）',
    result:'记录中',phase:'等待使能',rows:[],onset:null,off:null};
  r.deadline=performance.now()+r.base+r.hold+2500;
  records.unshift(r);
  try{persist();}catch{records.shift();notice='无法保存记录，请检查浏览器存储';render();return;}
  run=r;if(!arm()){endRun('未能使能');notice='未能使能，请检查反馈后重试';render();}
}
$('motors').innerHTML=Reports.names.map((n,i)=>'<div class="rm-motor"><div class="rm-motor-header"><strong>ID '+(i+1)+' · '+n+'</strong><span class="rm-online"></span></div><div class="rm-reading"><strong class="actual">—</strong> 实际 rpm</div><div class="rm-motor-detail"><span>目标 <b class="target"></b> rpm</span><span>电流 <b class="current"></b> raw</span><span><b class="temp"></b> °C</span></div></div>').join('');
$('connect').onclick=connect;$('enable').onclick=arm;$('stop').onclick=()=>stop('手动停止');$('start').onclick=startTest;
all('view').forEach(el=>el.onclick=()=>{
  if(el.dataset.view===view)return;
  if(active||armOffer||run)stop('切换页面');view=el.dataset.view;
  all('view').forEach(b=>b.setAttribute('aria-pressed',String(b===el)));
  all('pane').forEach(p=>p.hidden=p.dataset.pane!==view);
  $('workspace').hidden=view==='report';$('report').hidden=view!=='report';showReport();
});
$('history').onchange=e=>{selected=records[+e.target.value];showReport();};
all('export').forEach(el=>el.onclick=()=>{
  if(!selected)return;
  const kind=el.dataset.export, blob=new Blob([Reports[kind](selected)],{type:kind==='html'?'text/html;charset=utf-8':'text/csv;charset=utf-8'});
  const a=document.createElement('a');a.href=URL.createObjectURL(blob);a.download='C620-'+selected.date.replace(/[^0-9]+/g,'-')+'.'+kind;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
});
$('speed').oninput=()=>{$('speed-label').textContent=$('speed').value+' rpm';};
const presetFields=[...all('target'),$('baseline'),$('hold'),$('notes'),$('tolerance')];
let saved=[];
try{saved=JSON.parse(localStorage.getItem('c620.presets')||'[]');}catch{}
function presetList(){while($('preset').options.length>2)$('preset').remove(2);
  saved.forEach((_,i)=>$('preset').add(new Option('自定义 '+(i+1))));}
presetList();
$('save').onclick=()=>{
  if(presetFields.some(el=>!el.checkValidity()))return;
  saved.push(presetFields.map(el=>el.value));
  try{localStorage.setItem('c620.presets',JSON.stringify(saved));presetList();$('preset').selectedIndex=saved.length+1;}catch{saved.pop();notice='保存预设失败';render();}
};
$('preset').onchange=()=>{const n=$('preset').selectedIndex, values=n>=2?saved[n-2]:[150,n?0:150,n?0:150,n?0:150,0.5,2,'空载台架',''];
  presetFields.forEach((el,i)=>el.value=values[i]);};
$('pause').onclick=()=>{frozen=frozen?null:historyRows.slice();$('pause').textContent=frozen?'继续显示':'暂停回看';plot();};
$('clear').onclick=()=>{historyRows=[];if(frozen)frozen=[];plot();};
all('metric').forEach(el=>el.onclick=()=>{metric=el.dataset.metric;all('metric').forEach(b=>b.setAttribute('aria-pressed',String(b===el)));plot();});
window.addEventListener('keydown',e=>{
  if(e.code==='Space'){if(active||armOffer||run){e.preventDefault();stop('空格停止');}return;}
  if(!active||run||view!=='drive'||e.target.matches?.('input,select,textarea')||e.ctrlKey||e.altKey||e.metaKey)return;
  const k=e.key.toLowerCase();if(['w','s','a','d','q','e'].includes(k)){e.preventDefault();keys.add(k);}
});
window.addEventListener('keyup',e=>keys.delete(e.key.toLowerCase()));
for(const el of all('stick')){
  const name=el.dataset.stick;
  const move=e=>{if(sticks[name]?.id!==e.pointerId)return;
    const rect=el.getBoundingClientRect();let x=(e.clientX-rect.left)/rect.width*2-1,y=name==='yaw'?0:1-(e.clientY-rect.top)/rect.height*2;
    const length=Math.max(1,Math.hypot(x,y));x/=length;y/=length;sticks[name]={id:e.pointerId,x,y};
    el.lastElementChild.style.left=(50+34*x)+'%';el.lastElementChild.style.top=(50-34*y)+'%';};
  el.onpointerdown=e=>{if(!active||run||view!=='drive'||sticks[name]||e.button!==0)return;
    el.setPointerCapture(e.pointerId);sticks[name]={id:e.pointerId};move(e);};
  el.onpointermove=move;
  el.onpointerup=el.onpointercancel=el.onlostpointercapture=e=>{if(sticks[name]?.id!==e.pointerId)return;
    sticks[name]=null;el.lastElementChild.style.left='50%';el.lastElementChild.style.top='50%';};
}
function focusStop(){if(active||armOffer||run)stop('页面失去焦点');}
window.addEventListener('blur',focusStop);window.addEventListener('pagehide',focusStop);
document.addEventListener('visibilitychange',()=>{if(document.hidden)focusStop();});
setInterval(()=>{
  if(run&&performance.now()>run.deadline)stop('测试总时限已到');
  if(link&&sample&&!fresh()){
    if(active||armOffer||run)stop('遥测中断');
    else notice='遥测已过期';
  }
  render();if(view!=='report')plot();
},100);
window.addEventListener("DOMContentLoaded",()=>{showReport();render();plot();});
