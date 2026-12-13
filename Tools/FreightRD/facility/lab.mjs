import {validate,cfg,id,num,assert,cargo} from '../base/core.mjs';
export function terminal(input){
 const d=validate(structuredClone(input)),cache=new Map(),bookings=[],closed=new Set();
 let clock=d.now;
 const services=()=>d.services.map(s=>({...s,available:s.available&&!closed.has(s.node)&&d.network.nodes.find(n=>n.id===s.node).landingBerths>0}));
 function submit(r){
  const fail=code=>({key:r?.key||'invalid',code,posted:false,simulation:true});
  if(!id(r?.key))return fail('Key');
  const prior=cache.get(r.key),signature=JSON.stringify(r);
  if(prior)return prior.signature===signature?{...structuredClone(prior.out),replay:true}:fail('KeyConflict');
  const finish=out=>{cache.set(r.key,{signature,out:structuredClone(out)});return out};
  const reject=code=>finish(fail(code));
  const j=d.contracts.find(x=>x.contractId===r.contractId),node=d.network.nodes.find(n=>n.id===r.node);
  if(!node||!services().find(s=>s.node===r.node)?.available)return reject('Unsupported');
  if(!j||!['pickup','deliver','return','store'].includes(r.kind))return reject('Operation');
  if(node.services&&!node.services.includes(j.service))return reject('UnsupportedService');
  if(node.interactionPoints&&!node.interactionPoints.includes(r.point))return reject('UnknownPoint');
  if(!num(r.at,clock)||!num(r.units,1,j.units)||!Number.isInteger(r.units))return reject('Range');
  const pickup=r.kind==='pickup',store=r.kind==='store',ret=r.kind==='return';
  if(!store&&((pickup||ret?j.origin:j.destination)!==node.id||ret!==j.returning))return reject('WrongFacility');
  if(store&&![j.origin,j.destination].includes(node.id))return reject('WrongFacility');
  if(!r.parked||r.parked!==true)return reject('NotParked');
  if(!id(r.evidence)||r.approved!==true||r.kind!=='store'&&r.point!==node.id+(pickup||ret?'/PICKUP/01':'/DELIVERY/01'))return reject('NoHostEvidence');
  if(bookings.some(b=>!b.cancelled&&b.evidence===r.evidence))return reject('DuplicateEvidence');
  const item=cargo(j.cargo);
  if(pickup&&(!item.requiredEquipment.every(x=>d.vehicle.equipment?.includes(x))||!item.requiredLicenses.every(x=>d.vehicle.licenses?.includes(x))))return reject('Equipment');
  if(pickup&&(r.units*item.massKg>d.vehicle.massKg||r.units*item.volumeM3>d.vehicle.volumeM3))return reject('Capacity');
  if(store&&!num(r.hold,1,86400))return reject('Duration');
  const s=d.services.find(x=>x.node===node.id);
  const free=Array(node.landingBerths).fill(r.at);
  for(const slot of bookings)if(!slot.cancelled&&slot.node===node.id)free[slot.bay]=Math.max(free[slot.bay],slot.end);
  const start=Math.min(...free),end=start+s.seconds,bay=free.indexOf(start);
  const until=store?end+r.hold:end;
  const held=bookings.filter(b=>!b.cancelled&&b.kind==='store'&&b.node===node.id&&b.cargo===j.cargo&&b.until>start&&b.start<until).reduce((v,b)=>v+b.units,0);
  if(!pickup&&(node.inventory[j.cargo]??0)+held+r.units>node.storagePerCargo)return reject('StorageFull');
  const out={...fail('Scheduled'),profile:node.type,contractId:j.contractId,kind:r.kind,evidence:r.evidence,node:node.id,cargo:j.cargo,units:r.units,bay,start,end,until,wait:start-r.at,
   documentId:'SIM/'+r.key,feeIncludedCents:s.feeCents,additionalCents:0,quotedPickupCents:j.pickupFeesCents,
   handlingCents:100*(cfg.cost.handling+j.units*cfg.cost.package)+[j.origin,j.destination].reduce((v,n)=>v+d.services.find(x=>x.node===n).feeCents,0)};
  bookings.push(out);return finish(structuredClone(out));
 }
 return {submit,services,receipts:()=>structuredClone(bookings),
  advance(t){assert(num(t,clock),'Clock');clock=t},
  cancel(key){const b=bookings.find(b=>b.key===key);if(!b||b.cancelled||b.start<=clock)return false;b.cancelled=true;cache.get(key).out.cancelled=true;return true},
  outage(node){closed.add(node);for(const b of bookings)if(b.node===node&&b.end>clock){b.cancelled=true;cache.get(b.key).out.cancelled=true}},
  reopen(node){closed.delete(node)}
 };
}
export function ticket(j,kind,key,at=0){
 const node=kind==='deliver'?j.destination:j.origin;
 return {key,kind,at,contractId:j.contractId,node,point:node+(kind==='deliver'?'/DELIVERY/01':'/PICKUP/01'),units:j.units,parked:true,evidence:'fixture/'+key,approved:true,hold:3600};
}
export function queue(d,{count=4,mode='normal'}={}){
 assert(Number.isInteger(count)&&num(count,1,1000),'Queue');
 const t=terminal(d),j=d.contracts[0],receipts=[];
 if(mode==='outage')t.outage(j.origin);
 for(let k=0;k<count;k++){
  const q=ticket(j,mode==='storage'?'store':'pickup','sample'+k,d.now+5*k);
  if(mode==='unparked')q.parked=false;
  if(mode==='orbital')q.node='UNBOUND';
  receipts.push(t.submit(q));
 }
 return {services:t.services(),receipts,posted:false};
}
