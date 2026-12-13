import {spawnSync} from 'node:child_process';
import {mkdtempSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {validate,assert,cargo,num} from '../base/core.mjs';
let exe;
function compile(){
 if(exe)return;
 const folder=mkdtempSync(join(tmpdir(),'star-rd-'));
 process.on('exit',()=>rmSync(folder,{recursive:true,force:true}));
 const path=join(folder,process.platform==='win32'?'solve.exe':'solve');
 const p=spawnSync(process.env.CXX||'g++',['-std=c++17','-O2',fileURLToPath(new URL('solve.cpp',import.meta.url)),'-o',path],{encoding:'utf8'});
 if(p.status!==0)throw Error(p.stderr||'C++17 compiler unavailable');exe=path;
}
export function optimize(d,{budget=600,empty=5,time=1}={}){
 validate(d);compile();
 assert(Number.isInteger(budget)&&num(budget,d.contracts.length,10000)&&num(empty)&&num(time),'Budget');
 const edges=d.network.edges, service=node=>d.services.find(x=>x.node===node);
 const data=[[d.seed,budget,empty,time,d.start,d.now,d.vehicle.massKg,d.vehicle.volumeM3,edges.length],
 ...edges.map(e=>[e.origin,e.destination,e.physicalKm,e.travelSeconds,e.handlingSeconds,e.operatingCostCents]),[d.contracts.length]];
 let rewardCents=0,fees=0;
 for(const j of d.contracts){
  for(const key of [j.origin,j.destination]){
   const site=d.network.nodes.find(n=>n.id===key);
   assert(!site.services||site.services.includes(j.service),'UnsupportedService');
  }
  const c=cargo(j.cargo),a=service(j.origin),b=service(j.destination);
  assert((a.available||(!j.returning&&j.aboard===j.units))&&(b.available||j.returning),'NoService');
  assert(j.returning||(c.requiredEquipment.every(k=>d.vehicle.equipment?.includes(k))&&c.requiredLicenses.every(k=>d.vehicle.licenses?.includes(k))),'Equipment');
  data.push([j.contractId,j.origin,j.destination,j.units-j.aboard,j.aboard,c.massKg,c.volumeM3,+(j.dedicated||j.service==='Dedicated'),+j.returning,j.earliest,j.deadline,a.seconds,b.seconds]);
  if(!j.returning)rewardCents+=j.rewardCents;
  if(!j.aboard)fees+=j.pickupFeesCents;
 }
 const p=spawnSync(exe,[],{input:data.map(a=>a.join(' ')).join('\n')+'\n',encoding:'utf8',timeout:30000});
 assert(p.status===0,'Solver exit or timeout');
 const results=p.stdout.trim().split('\n').map(line=>{
  const [algorithm,ms,code,score,cost,km,blank,seconds,...parts]=line.split(' ');
  const runtimeMs=+ms;
  if(code!=='OK')return {algorithm,code,runtimeMs};
  const stops=[];let volume=0;
  for(let k=0;k<parts.length;k+=13){
   const [contractId,node,point,kind,units,arrival,departure,kg,m3,before,vol,leg,slack]=parts.slice(k,k+13);
   stops.push({contractId,node,point,kind,units:+units,arrival:+arrival,departure:+departure,kgAfter:+kg,m3After:+m3,slack:+slack,legKm:+leg});
   volume+=Math.max(+before/d.vehicle.massKg,+vol/d.vehicle.volumeM3)*leg;
  }
  const costCents=+cost+fees,netCents=rewardCents-costCents;
  return {algorithm,code,score:+score,km:+km,seconds:+seconds,emptyRate:+km?+blank/+km:0,
    utilization:+km?volume/+km:0,netCents,rewardCents,costCents,transportCents:+cost,pickupFeesCents:fees,
    perHourCents:+seconds?3600*netCents/+seconds:null,atRisk:stops.filter(s=>s.kind!=='pickup'&&s.slack<=300&&d.contracts.find(j=>j.contractId===s.contractId).deadline>0).length,runtimeMs,stops};
 });
 const elapsed=results.map(x=>x.runtimeMs);
 for(const [i,r] of results.entries()){r.stageMs=r.runtimeMs;if(i===2||i===3||i===4)r.runtimeMs+=elapsed[0]+elapsed[1]+(i===3?elapsed[2]:0)}
 const valid=results.filter(r=>r.code==='OK');
 const fields=['costCents','seconds','emptyRate','atRisk'];
 for(const r of valid)r.pareto=!valid.some(x=>fields.every(k=>x[k]<=r[k])&&fields.some(k=>x[k]<r[k]));
 return {results,best:[...valid].sort((a,b)=>a.score-b.score)[0]??null};
}
// The host supplies an authoritative mid-trip snapshot. Only its future is planned.
export function insert(snapshot,newJob,opts){
 const before=optimize(snapshot,opts),updated=structuredClone(snapshot);
 updated.contracts.push(structuredClone(newJob));const after=optimize(updated,opts);
 return {before,after,acceptedForStudy:!!after.best,delta:after.best&&before.best?after.best.netCents-before.best.netCents:null};
}
