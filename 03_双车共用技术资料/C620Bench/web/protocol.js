'use strict';
const BenchProtocol = (() => {
  function crc(bytes) {
    let value = 65535;
    for (const b of bytes) {
      value ^= b << 8;
      for (let n=0;n<8;n++) value = ((value<<1) ^ ((value&32768)?0x1021:0)) & 65535;
    }
    return value;
  }
  function command(op,targets,offer) {
    const bytes=new Uint8Array(17), view=new DataView(bytes.buffer);
    bytes.set([198,32,op]);
    targets.forEach((v,i)=>view.setInt16(3+i*2,v,true));
    view.setUint32(11,offer,true);
    view.setUint16(15,crc(bytes.subarray(0,15)),true);
    return bytes;
  }
  function mix(f,l,r,limit,id) {
    const v=id?[1,2,3,4].map(i=>i===id?f:0):[f-l-r,f+l+r,f+l-r,f-l+r];
    const scale=Math.max(1,...v.map(n=>Math.abs(n)/limit));
    return v.map(n=>Math.round(n/scale)||0);
  }
  function decode() {
    let pending=[];
    return chunk=>{
      const bytes=Uint8Array.from(pending.concat(Array.from(chunk))), result=[];
      let i=0;
      while(i+1<bytes.length) {
        const type=bytes[i+1], size=type===33?33:type===34?29:type===35?40:0;
        if(bytes[i]!==198 || !size){i++;continue;}
        if(i+size>bytes.length) break;
        const view=new DataView(bytes.buffer,i,size);
        const u16=p=>view.getUint16(p,true), u32=p=>view.getUint32(p,true);
        const four=p=>[0,1,2,3].map(j=>view.getInt16(p+2*j,true));
        if(crc(bytes.subarray(i,i+size-2))!==u16(size-2)){i++;continue;}
        if(type===35){
          const gains=[0,1,2,3].map(j=>{
            const p=6+j*8;
            return [u16(p)/100,u16(p+2)/32000,u16(p+4)/100,view.getUint8(p+6),view.getUint8(p+7)*5];
          });
          result.push({type,offer:u32(2),gains});
          i+=size;
          continue;
        }
        result.push(type===33?{type,armed:!!bytes[i+2],mask:bytes[i+3],ready:!!bytes[i+4],
          target:four(5),rpm:four(13),count:u16(21),offer:u32(23),ack:u32(27)}:
          {type,offer:u32(2),tick:u32(6),seq:u32(10),current:four(14),
           temp:Array.from(bytes.slice(i+22,i+26)),reason:bytes[i+26]});
        i+=size;
      }
      pending=Array.from(bytes.slice(i));
      return result;
    };
  }
  return {crc,command,mix,decode};
})();
if(typeof module!=='undefined') module.exports=BenchProtocol;
