import {cfg,network,assert,validate,num} from '../base/core.mjs';
import {createIndustry} from '../../EconomyLab/industry.mjs';
import {simulate,strategies} from '../../EconomyLab/simulation.mjs';
export const quant=(a,p)=>[...a].sort((x,y)=>x-y)[Math.floor((a.length-1)*p)]??null;
export const dist=a=>({p10:quant(a,.1),p50:quant(a,.5),p90:quant(a,.9)});
export function region({days=30,seed=84127,npc=2,shock=false,doc=network(),services=[]}={}){
 const start=performance.now(),c=structuredClone(cfg),net=structuredClone(doc);
 assert([30,365,3650].includes(days)&&Number.isInteger(npc)&&num(npc,0,10)&&Number.isInteger(seed),'Scenario');
 c.industry.npcUnits=npc;
 for(const e of net.edges)e.handlingSeconds+=services.find(s=>s.node===e.destination)?.seconds??0;
 const offline=new Set(services.filter(s=>!s.available).map(s=>s.node));
 net.edges=net.edges.filter(e=>!offline.has(e.origin)&&!offline.has(e.destination));
 const w=createIndustry(net,c),initial=structuredClone(w.stores),baseline=structuredClone(w.flows);
 const hub=w.nodes.find(n=>n.type==='Distribution');assert(hub,'Hub');
 const startTime=w.time;
 const targets=w.nodes.flatMap(n=>Object.keys(c.industry.profiles[{Processing:'Medium',Distribution:'Hub',Extraction:'Small'}[n.type]].targets).map(k=>[n,k]));
 const edges=w.network.outbound, saved=structuredClone(edges),imports=structuredClone(c.industry.profiles.Hub.imports);
 const trace=[],daily=[],begin=Math.floor(days*.3),end=Math.floor(days*.5);
 let recovered=null,reference=0,gaps=0,missing=0,flips=0,prev=0;
 for(let day=1;day<=days;day++){
  if(shock&&day===begin){
   edges.get(hub.id).clear();for(const m of edges.values())m.delete(hub.id);
   c.industry.profiles.Hub.imports={};
  }
  if(shock&&day===end){
   for(const [k,v] of saved)edges.set(k,v);
   c.industry.profiles.Hub.imports=imports;
  }
  if(shock&&day>=end)c.industry.profiles.Hub.imports=(day+seed)%7===0?{}:imports;
  while(w.time<startTime+day*86400)w.step();
  let need=0,lanes=0;
  for(const [to,k] of targets){
   const q=w.need(to,k);need+=q;
   if(q>0)for(const from of w.nodes)if(edges.get(from.id).has(to.id)&&w.stores.get(from.id)[k]>0)lanes++;
  }
  if(!lanes)gaps++;
  missing+=need;
  const diff=Math.sign(need-daily.at(-1));
  if(diff&&prev&&diff!==prev)flips++;if(diff)prev=diff;
  daily.push(need);
  if(day===begin-1)reference=need;
  if(shock&&day>=end&&recovered===null&&Math.abs(need-reference)<=.1*reference)recovered=day-end;
  if([1,7,30,90,365,3650,begin,end,days].includes(day)||day%Math.ceil(days/60)===0)
   trace.push({day,need,lanes,inTransit:w.shipments.length});
 }
 let departures=0;
 for(const item of c.cargo){
  const k=item.id;
  let residual=0,transit=0;
  for(const node of w.nodes){
   const v=w.stores.get(node.id)[k]??0;
   assert(v>=0&&v<=node.storagePerCargo,'Storage');
   residual+=v-(initial.get(node.id)[k]??0);
   for(const flow of ['consumed','recipeInputs','produced','externalImports','npcDepartures','npcArrivals']){
    const key=k+'/'+flow,amt=(w.flows.get(node.id)[key]??0)-(baseline.get(node.id)[key]??0);
    if(flow==='npcDepartures'){departures+=amt;transit+=amt}if(flow==='npcArrivals')transit-=amt;
    residual+=(['consumed','recipeInputs','npcDepartures'].includes(flow)?1:-1)*amt;
   }
  }
  const traveling=list=>list.filter(s=>s.cargo===k).reduce((v,s)=>v+s.units,0);
  assert(residual===0&&transit===traveling(w.shipments)-traveling(net.npcShipments??[]),'Conservation '+k);
 }
 return {synthetic:true,days,seed,npc,shock,shortage:missing/days,distribution:dist(daily),flips,gaps,departures,recovered,trace,conserved:true,runtimeMs:performance.now()-start};
}
export function career({seed=84127,strategy='Experienced',scale=1,rate=0,premium=1,doc=network()}={}){
 const start=performance.now(),c=structuredClone(cfg);
 assert(Object.hasOwn(strategies,strategy)&&num(scale,.25,3)&&num(rate,0,500)&&num(premium,0,3),'Career');
 c.ship.massKg*=scale;c.ship.volumeM3*=scale;c.ship.operatingCostCR=rate;
 for(const k in c.handlingPremium)c.handlingPremium[k]*=premium;
 const s=simulate(c,{strategy,seed,generated:10000,careers:20,networkDocument:doc});
 const lanes={},cash=[],upgrade=[],risks={};
 for(let i=0;i<20;i++){
  const b=s.balances.filter(v=>v.career===i);
  cash.push(b.at(-1)?.balanceCents??Math.round(c.startingBalanceCR*100));
  const first=b.find(v=>v.ownedUpgrade);if(first)upgrade.push(first.order);
 }
 for(const x of s.contracts){
  const l=x.origin+'>'+x.destination;
  const a=lanes[l]??={count:0,profit:0,minutes:0};a.count++;a.profit+=x.profitCents-x.unallocatedCents;a.minutes+=x.realMinutes;
  const r=risks[x.service]??={reward:0,damage:0,delay:0,count:0};r.reward+=x.rewardCents;r.damage+=x.damageCents;r.delay+=x.delayCents;r.count++;
 }
 const ranks=Object.entries(lanes).map(([lane,v])=>({lane,...v,perHour:v.minutes?60*v.profit/v.minutes:0})).sort((a,b)=>b.perHour-a.perHour);
 return {seed,scale,rate,premium,strategy,synthetic:true,perHour:s.summary.profitPerRealHourCents,
  cash:dist(cash),positive:cash.filter(v=>v>100*c.startingBalanceCR).length,upgradeOrder:dist(upgrade),upgraded:upgrade.length,
  risks,ranks,zeroTimeGain:s.contracts.filter(x=>x.realMinutes<=0&&x.profitCents>0).length,runtimeMs:performance.now()-start};
}
export function impact(d,plan){
 validate(d);
 const w=createIndustry(d.network,cfg);
 const demand=w.nodes.flatMap(n=>cfg.cargo.map(x=>({node:n.id,cargo:x.id,need:w.need(n,x.id)}))).filter(x=>x.need);
 if(!plan)return demand;
 const remain=structuredClone(demand);
 const used=new Set();
 for(const stop of plan.stops){
  if(stop.kind!=='deliver')continue;
  const j=d.contracts.find(x=>x.contractId===stop.contractId);
  assert(j&&j.destination===stop.node&&!used.has(j.contractId)&&stop.units===j.units,'Evidence');
  used.add(j.contractId);
  const q=remain.find(x=>x.node===j.destination&&x.cargo===j.cargo);
  if(q)q.need=Math.max(0,q.need-stop.units);
 }
 return demand.map((x,i)=>({node:x.node,cargo:x.cargo,before:x.need,after:remain[i].need}));
}
import {syntheticAuthority,candidate} from './benchmark.mjs';
import {ContractMarket} from '../../MarketRuntimeLab/market.mjs';
export function competition(npc,at){
 const authority=syntheticAuthority({total:100,stock:110});
 const market=new ContractMarket({authority,config:{npc,npcWindowSeconds:0,reviewSeconds:30}});
 for(let i=0;i<100;i++)assert(market.publish(candidate('case'+i,{minDisplaySeconds:30*(1+i%4)})).success,'Publish');
 market.advanceTo(at);
 const counts={};
 for(let i=0;i<100;i++){
  const status=market.getOffer('case'+i).marketStatus;counts[status]=(counts[status]||0)+1;
 }
 return {npc,at,counts};
}
export function routeStrategy(d,p){
 validate(d);
 assert(Array.isArray(p?.stops)&&p.stops.length>0&&p.seconds>0,'Plan');
 let current=d.start,last=d.now,transport=0;
 const done=new Set(),loaded=new Set(d.contracts.filter(j=>j.aboard===j.units).map(j=>j.contractId));
 for(const s of p.stops){
  const j=d.contracts.find(j=>j.contractId===s.contractId);
  assert(j&&!done.has(j.contractId)&&s.departure>=s.arrival&&s.arrival>=last,'Sequence');
  const edge=d.network.edges.find(e=>e.origin===current&&e.destination===s.node);
  if(current!==s.node){assert(edge&&s.arrival>=last+edge.travelSeconds-.001,'Edge');transport+=edge.operatingCostCents}
  const service=d.services.find(x=>x.node===s.node);
  assert(service?.available&&s.departure-s.arrival+.001>=service.seconds,'Service');
  if(s.kind==='pickup'){
   assert(!loaded.has(j.contractId)&&s.node===j.origin&&s.units===j.units-j.aboard,'Pickup');loaded.add(j.contractId);
  }else{
   assert(loaded.has(j.contractId)&&s.kind===(j.returning?'return':'deliver')&&s.node===(j.returning?j.origin:j.destination)&&s.units===j.units,'Delivery');done.add(j.contractId);
  }
  last=s.departure;current=s.node;
 }
 const revenue=d.contracts.reduce((v,j)=>v+(j.returning?0:j.rewardCents),0);
 const fees=d.contracts.reduce((v,j)=>v+(j.aboard?0:j.pickupFeesCents),0);
 assert(done.size===d.contracts.length&&p.rewardCents===revenue&&p.netCents===revenue-fees-transport&&p.costCents===fees+transport&&Math.abs(last-d.now-p.seconds)<.001,'Reconcile');
 return {projectedNetCents:p.netCents,perHour:3600*p.netCents/p.seconds,impact:impact(d,p),posted:false};
}
