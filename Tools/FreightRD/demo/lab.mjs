import {fixture,validate,assert} from '../base/core.mjs';
import {terminal,ticket} from '../facility/lab.mjs';
import {optimize} from '../route/lab.mjs';
import {impact,routeStrategy} from '../economy/lab.mjs';
export function demo(source=fixture(),options={}){
 const d=validate(structuredClone(source));
 const demand=impact(d),t=terminal(d);
 if(options.outage)t.outage(d.contracts[0].destination);
 d.services=t.services();
 const allocation=new Map();
 d.contracts=d.contracts.filter(j=>{
  const q=demand.find(x=>x.node===j.destination&&x.cargo===j.cargo);
  const n=d.network.nodes.find(x=>x.id===j.origin);
  const key=j.origin+'/'+j.cargo,dest=j.destination+'/'+j.cargo;
  if(j.returning||j.aboard||!q||q.need<(allocation.get('d'+dest)||0)+j.units||
     (n.inventory[j.cargo]??0)<(allocation.get(key)||0)+j.units)return false;
  allocation.set(key,(allocation.get(key)||0)+j.units);
  allocation.set('d'+dest,(allocation.get('d'+dest)||0)+j.units);
  return true;
 });
 assert(d.contracts.length,'NoDemand');
 const provisional=structuredClone(d);provisional.services.forEach(s=>s.seconds=0);
 const initial=optimize(provisional,options).best;
 const {best:plan,results}=optimize(d,options);assert(plan,'Infeasible');
 const receipts=[];
 for(const [index,s] of plan.stops.entries()){
  const j=d.contracts.find(x=>x.contractId===s.contractId);
  const service=d.services.find(x=>x.node===s.node);
  const r=t.submit(ticket(j,s.kind,'step'+index,s.departure-service.seconds));
  assert(r.code==='Scheduled'&&Math.abs(r.end-s.departure)<.001,'Reservation mismatch');
  receipts.push(r);
 }
 const projected=routeStrategy(d,plan);
 return {synthetic:true,initialSeconds:initial?.seconds,plan,results,demand,facility:{services:d.services,receipts},impact:projected.impact,projected,scenario:d,
  events:receipts.map(r=>({id:r.documentId,kind:r.kind,time:r.end}))};
}
