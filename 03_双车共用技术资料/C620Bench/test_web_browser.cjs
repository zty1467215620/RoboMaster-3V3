// Run against a separate headless Edge profile with the bench page open on localhost.
const assert=require('node:assert/strict');
async function exercise(){
  const delay=ms=>new Promise(r=>setTimeout(r,ms));
  const check=(v,msg)=>{if(!v)throw Error(msg);};
  check(!link&&!active&&$('enable').disabled,'initial state');
  const gains=Array.from({length:4},()=>[600,1000,0,0]);
  let enabled=false,ack=0,offer=0,commandTargets=zero(),feed,seq=0;
  const readable=new ReadableStream({start(c){feed=c;}});
  const writable=new WritableStream({write(bytes){
    const v=new DataView(bytes.buffer,bytes.byteOffset);
    if(bytes[2]===3){enabled=false;ack=0;commandTargets=zero();}
    else if(v.getUint32(11,true)===offer){
      if(bytes[2]>=16&&bytes[2]<=19&&!enabled) gains[bytes[2]-16]=zero().map((_,j)=>v.getUint16(3+j*2,true));
      if(bytes[2]===1){enabled=true;ack=offer;}
      if(bytes[2]===2&&enabled)commandTargets=zero().map((_,i)=>v.getInt16(3+2*i,true));
    }
  }});
  const port={open:async()=>{},close:async()=>{},readable,writable};
  Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>port}});
  await connect();
  const timer=setInterval(()=>{
    const b=new Uint8Array(33),v=new DataView(b.buffer);
    b.set([198,33,+enabled,15,1]);v.setUint32(23,++offer,true);v.setUint32(27,ack,true);
    commandTargets.forEach((n,i)=>{v.setInt16(5+2*i,n,true);v.setInt16(13+2*i,n,true);});
    v.setUint16(31,BenchProtocol.crc(b.slice(0,31)),true);
    const e=new Uint8Array(29),d=new DataView(e.buffer);e.set([198,34]);d.setUint32(2,offer,true);
    d.setUint32(6,++seq*25,true);d.setUint32(10,seq,true);e.fill(24,22,26);
    d.setUint16(27,BenchProtocol.crc(e.slice(0,27)),true);
    const g=new Uint8Array(40),gv=new DataView(g.buffer);
    g.set([198,35]);gv.setUint32(2,offer,true);
    gains.flat().forEach((n,j)=>gv.setUint16(6+2*j,n,true));
    gv.setUint16(38,BenchProtocol.crc(g.slice(0,38)),true);
    feed.enqueue(Uint8Array.from([...e,...g,...b]));
  },25);
  try{
    await delay(220);check(!$('enable').disabled&&sample.temp[0]===24,'ready with extension');
    document.querySelector('[data-view=tune]').click();
    all('gain')[0].value='4.5';$('apply').click();await delay(250);
    check(sample.gains[0][0]===4.5&&sample.gains[1][0]===6&&!pendingGain,'gain write/read');
    document.querySelector('[data-view=drive]').click();
    $('enable').click();await delay(130);check(active,'ARM acknowledgement');
    document.body.dispatchEvent(new KeyboardEvent('keydown',{key:'w',bubbles:true}));await delay(120);
    check(commandTargets.every(v=>v===150),'forward');
    document.body.dispatchEvent(new KeyboardEvent('keyup',{key:'w',bubbles:true}));await delay(100);
    check(commandTargets.every(v=>v===0),'release');
    window.dispatchEvent(new Event('blur'));await delay(150);check(!enabled&&!active,'focus loss');
    document.querySelector('[data-view=test]').click();$('hold').value='0.3';$('baseline').value='0.1';
    $('start').click();await delay(2300);check(selected?.result==='完成'&&!enabled,'fixed test '+selected?.result);
    check(selected.rows.some(s=>s.phase==='保持')&&selected.rows.some(s=>s.phase==='滑停'),'sample stages');
    check(Reports.csv(selected).includes('ID4_temp_C')&&Reports.html(selected).includes('<svg'),'exports');
    check(JSON.parse(localStorage.getItem('c620.runs.1'))[0].result==='完成','persist');
    document.querySelector('[data-view=report]').click();check(!$('report').hidden,'report page');
    check(selected.gains[0][0]===4.5&&Reports.html(selected).includes('4.5/'),'gain snapshot');
    const prior={...selected,date:'baseline'};
    check(Reports.compare(selected,[selected,prior]).includes('0.0 → 0.0'),'same-condition comparison');
    const files=[];
    const click=HTMLAnchorElement.prototype.click;
    HTMLAnchorElement.prototype.click=function(){files.push({name:this.download,url:this.href});};
    try{
      document.querySelector('[data-export=html]').click();
      document.querySelector('[data-export=csv]').click();
      check(files.length===2&&files[0].name.endsWith('.html')&&files[1].name.endsWith('.csv'),'download names');
      const contents=await Promise.all(files.map(async f=>(await fetch(f.url)).text().then(t=>t)));
      check(contents[0].includes('四电机台架测试报告')&&contents[1].split('\r\n').length===selected.rows.length+1,'download contents');
    }finally{HTMLAnchorElement.prototype.click=click;}
    const phases=[...new Set(selected.rows.map(s=>s.phase))],sampleCount=selected.rows.length;
    document.querySelector('[data-view=test]').click();await delay(150);
    $('start').click();await delay(250);$('stop').click();await delay(120);
    check(!enabled&&selected.result.includes('中断')&&selected.rows.length>0,'interrupted test');
    return {samples:sampleCount,phases,exportCount:files.length,interrupted:selected.result,stages:[...new Set(selected.rows.map(s=>s.phase))]};
  }finally{clearInterval(timer);await disconnect('结束');}
}
(async()=>{
  const pages=await(await fetch('http://127.0.0.1:9386/json/list')).json();
  const target=pages.find(p=>p.url==='http://127.0.0.1:8765/');
  assert.ok(target,'open console in isolated test browser');
  const ws=new WebSocket(target.webSocketDebuggerUrl);
  await new Promise(resolve=>ws.onopen=resolve);
  let id=0;const pending=new Map();
  ws.onmessage=e=>{const m=JSON.parse(e.data);pending.get(m.id)?.(m);};
  const send=(method,params={})=>new Promise(resolve=>{pending.set(++id,resolve);ws.send(JSON.stringify({id,method,params}));});
  try{
    await send('Page.bringToFront');await send('Emulation.setFocusEmulationEnabled',{enabled:true});
    const r=await send('Runtime.evaluate',{expression:'('+exercise.toString()+')()',awaitPromise:true,returnByValue:true});
    if(r.result.exceptionDetails)throw Error(r.result.exceptionDetails.exception.description);
    console.log(r.result.result.value);
  }finally{ws.send(JSON.stringify({id:++id,method:'Browser.close'}));ws.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
