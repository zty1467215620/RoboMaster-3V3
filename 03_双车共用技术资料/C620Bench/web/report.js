'use strict';
const Reports=(()=>{
  const names=['左前','右前','左后','右后'], colors=['#1479ab','#d06824','#199079','#9b59ba'];
  const esc=s=>String(s).replace(/[&<>"']/g,ch=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[ch]));
  function chart(samples,ids,metric,windowMs) {
    const w=800,h=176,left=52,right=786,top=16,bottom=145;
    const last=samples.at(-1)?.t??0, start=windowMs?last-windowMs:samples[0]?.t??0;
    const rows=samples.filter(s=>s.t>=start), span=Math.max(1,last-start);
    const fields=metric==='current'?['current']:['target','rpm'];
    let limit=metric==='current'?100:50;
    for(const s of rows) for(const i of ids) for(const field of fields)
      if(s.mask&(1<<i)) limit=Math.max(limit,Math.abs(s[field]?.[i]??0));
    const x=t=>(left+(t-start)/span*(right-left)).toFixed(1);
    const y=v=>(top+(limit-v)/(2*limit)*(bottom-top)).toFixed(1);
    let svg='<svg viewBox="0 0 800 176" width="100%" role="img" aria-label="时间波形" xmlns="http://www.w3.org/2000/svg">';
    for(const v of [-limit,0,limit]) svg+='<path stroke="#adbac6" opacity=".5" d="M52 '+y(v)+'H786"/><text x="47" y="'+(+y(v)+4)+'" text-anchor="end" font-size="11" fill="#718195">'+v+'</text>';
    for(let j=0;j<=4;j++) svg+='<text x="'+x(start+j*span/4)+'" y="167" text-anchor="middle" font-size="11" fill="#718195">'+((windowMs?j/4-1:j/4)*span/1000).toFixed(1)+'s</text>';
    for(const i of ids) for(const f of fields){
      let path='',prev=null;
      for(const s of rows){
        const value=s[f]?.[i];
        if(value==null || !(s.mask&(1<<i))){prev=null;continue;}
        const continuous=prev&&!s.gap&&s.t-prev.t<125;
        path+=(continuous?'L':'M')+x(s.t)+' '+y(value)+' ';prev=s;
      }
      svg+='<path fill="none" stroke="'+colors[i]+'" stroke-width="2" '+(f==='target'?'stroke-dasharray="5 4" ':'')+'d="'+path+'"/>';
    }
    return svg+'</svg>';
  }
  function spread(rows,i){
    if(rows.length<2||rows.some(s=>s.gap))return null;
    const values=rows.map(s=>s.rpm[i]);
    const avg=values.reduce((sum,v)=>sum+v,0)/values.length;
    return [Math.sqrt(values.reduce((sum,v)=>sum+(v-avg)**2,0)/values.length),
      Math.max(...values)-Math.min(...values)];
  }
  function compare(r,records){
    if(!r||r.result!=='完成')return '';
    const old=records.slice(records.indexOf(r)+1).find(a=>a.result==='完成'&&a.hold===r.hold&&
      a.base===r.base&&a.notes===r.notes&&a.targets.join()===r.targets.join());
    if(!old)return '暂无同工况历史记录';
    const values=names.map((name,i)=>{
      const sigma=test=>spread(test.rows.filter(s=>s.phase==='保持'&&s.t>=test.onset+test.hold-Math.min(500,test.hold/2)&&(s.mask&(1<<i))),i)?.[0];
      const a=sigma(old),b=sigma(r);
      return name+' '+(a==null||b==null?'—':a.toFixed(1)+' → '+b.toFixed(1));
    });
    return '末段标准差 rpm（'+old.date+' → 本次）　'+values.join('　');
  }
  function metrics(run,i){
    const target=run.targets[i], rows=run.rows.filter(s=>s.phase==='保持'&&(s.mask&(1<<i)));
    const valid=rows.filter(s=>s.target[i]===target);
    const signed=target<0?-1:1;
    const peak=valid.length?signed*Math.max(...valid.map(s=>s.rpm[i]*signed)):null;
    const rise=target&&valid.find(s=>s.rpm[i]*signed>=Math.abs(target)*.9);
    const end=valid.filter(s=>s.t>=run.onset+run.hold-Math.min(500,run.hold/2));
    const mean=end.length>=2?end.reduce((a,s)=>a+s.rpm[i],0)/end.length:null;
    let since=null,settled=null;
    for(const s of run.rows.filter(s=>s.phase==='滑停'&&!s.armed)){
      if(s.gap||!(s.mask&(1<<i))||Math.abs(s.rpm[i])>10) since=null;
      if((s.mask&(1<<i))&&Math.abs(s.rpm[i])<=10){since??=s.t;if(s.t-since>=150){settled=since-run.off;break;}}
    }
    const error=mean==null?null:mean-target, fmt=v=>v==null?'—':v.toFixed(1);
    let grade='仅记录';
    if(run.tolerance!=null)grade=run.result!=='完成'||error==null||run.rows.some(s=>s.gap)?'数据不足':Math.abs(error)<=run.tolerance?'通过':'超差';
    const stats=spread(end,i);
    const band=Math.max(5,Math.abs(target)*0.05);
    const lastBad=valid.findLastIndex(s=>Math.abs(s.rpm[i]-target)>band);
    const settledAt=valid[lastBad+1];
    const stable=target&&run.result==='完成'&&settledAt&&!valid.some(s=>s.gap)&&valid.at(-1).t-settledAt.t>=200;
    const overshoot=target&&peak!=null?Math.max(0,(peak/target-1)*100).toFixed(1)+'%':'—';
    return [names[i],target,peak??'—',rise?Math.round(rise.t-run.onset)+' ms':'—',fmt(mean)+' / '+fmt(error),settled==null?'—':Math.round(settled)+' ms',grade,stats?stats[0].toFixed(1)+' / '+stats[1]:'—',overshoot,
      stable?Math.round(settledAt.t-run.onset)+' ms':'—'];
  }
  function table(run){return names.map((_,i)=>'<tr>'+metrics(run,i).map(v=>'<td>'+esc(v)+'</td>').join('')+'</tr>').join('');}
  function summary(r){return [r.date,r.result,r.notes,'基线 '+r.base/1000+' s','保持 '+r.hold/1000+' s','误差容限 '+(r.tolerance??'未设'),'采样 '+r.rows.length+' 帧',r.clock,r.gains?'Kp / Ki / Kd / 滤波 ms / 斜坡 ms　'+r.gains.map((g,i)=>names[i]+' '+g.join('/')).join('　'):'参数未记录'].join(' · ');}
  function csv(r){
    const header=['elapsed_ms','board_ms','seq','phase','armed','online_mask','gap','reason'];
    for(let i=1;i<=4;i++)for(const k of ['target_rpm','actual_rpm','current_raw','temp_C'])header.push('ID'+i+'_'+k);
    const t0=r.rows[0]?.t??0;
    return '\ufeff'+[header,...r.rows.map(s=>[Math.round(s.t-t0),s.tick,s.seq,s.phase,+s.armed,s.mask,+!!s.gap,s.reason,...names.flatMap((_,i)=>[s.target[i],...(s.mask&(1<<i)?[s.rpm[i],s.current?.[i],s.temp?.[i]]:[null,null,null])])])].map(row=>row.join(',')).join('\r\n');
  }
  function html(r){
    return '<!doctype html><meta charset="utf-8"><title>电机测试报告</title><style>body{font:16px system-ui;max-width:960px;margin:36px auto}table{border-collapse:collapse}td,th{padding:8px;border-bottom:1px solid #ccc}</style><h1>四电机台架测试报告</h1><p>'+esc(summary(r))+'</p><table><tr>'+['位置','目标 rpm','峰值 rpm','达到 90%','末段均值 / 误差 rpm','回零时间','判定','末段标准差 / 峰峰值','超调','稳定时间'].map(v=>'<th>'+v+'</th>').join('')+'</tr>'+table(r)+'</table><h2>转速 rpm</h2><p>虚线为目标，实线为实测。蓝 / 橙 / 绿 / 紫对应 ID 1 至 4。</p>'+chart(r.rows,[0,1,2,3],'rpm')+'<h2>反馈电流 raw</h2>'+chart(r.rows,[0,1,2,3],'current')+'<p>稳定时间按进入并持续留在 ±5%（至少 ±5 rpm）范围内至保持结束，且至少持续 200 ms 统计。回零按连续 150 ms 内转速绝对值 ≤ 10 rpm 统计。</p>';
  }
  return {compare,names,chart,summary,csv,table,html};
})();
