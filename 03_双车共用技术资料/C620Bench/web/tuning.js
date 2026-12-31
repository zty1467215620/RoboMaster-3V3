'use strict';
const fields=[
  ['Kp',0.1,10,0.01,6],['Ki / 周期',0,0.1,0.00003125,0.03125],
  ['Kd / 周期',0,5,0.01,0],['滤波 ms',0,100,1,0],['斜坡 ms',0,1000,5,0]
];
$('motor').replaceChildren(...Reports.names.map((name,i)=>new Option('ID '+(i+1)+' · '+name,i)));
$('gains').innerHTML=fields.map(([label,min,max,step])=>
  '<label class="rm-field">'+label+'<input required data-gain type="number" min="'+min+'" max="'+max+'" step="'+step+'"></label>').join('');
let loaded=false;
function fillGains(values){
  all('gain').forEach((el,i)=>el.value=values?.[i]??'');
  loaded=!!values;
}
$('motor').onchange=()=>{
  fillGains(sample?.gains?.[+$('motor').value]);
  $('gain-result').textContent='';
};
$('default').onclick=()=>fillGains(fields.map(row=>row[4]));
function canWrite(){
  return fresh()&&sample.gains&&sample.offer&&!sample.armed&&!active&&!armOffer&&!run&&
    sample.rpm.every(v=>Math.abs(v)<=10);
}
function updateGains(){
  const values=fresh()?sample.gains?.[+$('motor').value]:null;
  if(!link)loaded=false;
  if(values&&!loaded)fillGains(values);
  $('readback').textContent=values?'板端 Kp / Ki / Kd / 滤波 / 斜坡　'+values.join(' / '):
    fresh()?'等待调参固件回读':'请先连接串口';
  if(pendingGain){
    const ok=values&&values.every((v,i)=>v===pendingGain.values[i]);
    if(ok||performance.now()>pendingGain.until){
      $('gain-result').textContent=ok?'已确认板端参数':'回读未确认，请核对板端参数';
      pendingGain=null;
    }
  }
  for(const el of [$('motor'),$('default'),...all('gain')])el.disabled=!!pendingGain;
  $('apply').disabled=!!pendingGain||!canWrite();
}
$('apply').onclick=()=>{
  if(!canWrite()||pendingGain||!all('gain').every(el=>el.reportValidity()))return;
  const values=all('gain').map(el=>Number(el.value));
  const [p,i,d,filter,ramp]=values;
  const words=[Math.round(p*100),Math.round(i*32000),Math.round(d*100),filter+256*(ramp/5)];
  if(!send(16+Number($('motor').value),words,sample.offer)){
    $('gain-result').textContent='串口忙，请重试';return;
  }
  pendingGain={values,until:performance.now()+600};
  $('gain-result').textContent='等待回读';
  updateGains();
};
