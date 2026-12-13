import {readFileSync} from 'node:fs';
import {preview,tripCost} from '../../EconomyLab/model.mjs';
export const cfg=JSON.parse(readFileSync(new URL('../../../Config/LogisticsEconomy.json',import.meta.url)));
export const ids=['RF-01','R01-D1-S001','TEST-PLANT'];
export const assert=(value,code)=>{if(!value)throw Error(code)};
export const num=(v,lo=0,hi=1e8)=>Number.isFinite(v)&&v>=lo&&v<=hi;
export const id=v=>typeof v==='string'&&/^[A-Za-z0-9][A-Za-z0-9_./:-]{0,95}$/.test(v);
export const cargo=k=>cfg.cargo.find(x=>x.id===k);
export const fee=n=>n.type==='Distribution'?cfg.cost.hub:cfg.cost.ordinary;
export function network(){
 const nodes=ids.map((id,i)=>({id,type:['Distribution','Extraction','Processing'][i],region:1,
  latitude:0,longitude:i*2,landingBerths:1,storagePerCargo:32,
  inventory:structuredClone(cfg.industry.profiles[['Hub','Small','Medium'][i]].seed)}));
 const edges=[];
 for(const [i,origin] of ids.entries())for(const [j,destination] of ids.entries())if(i!==j){
   const physicalKm=[[0,447,311],[447,0,170],[311,170,0]][i][j],manualKm=cfg.route.quantumManualKm;
   const travelSeconds=Math.round(60*(cfg.route.approachMinutes+manualKm/cfg.route.manualSpeedKmMinute)+21+10*i);
   edges.push({origin,destination,physicalKm,travelSeconds,manualKm,quantumEligible:true,handlingSeconds:0,
    operatingCostCents:Math.round(100*tripCost(cfg.cost,travelSeconds/60,manualKm,1,0))});
 }
 return {schemaVersion:1,nodes,edges,calibrationSeconds:6};
}
export function fixture(){
 const net=network(),vehicle=structuredClone(cfg.ship);
 const contracts=[[0,1,'MEC02',2],[0,2,'FOD01',2],[1,0,'IND01',1],[2,0,'IND02',1]].map(([i,j,k,units],n)=>{
   const origin=ids[i],destination=ids[j],edge=net.edges.find(e=>e.origin===origin&&e.destination===destination);
   const q=preview(cfg,{...edge,calibrationSeconds:6,terminalFeesCR:fee(net.nodes[i])+fee(net.nodes[j])},null,{...cfg.starter,cargo:k,units});
   return {contractId:n?'LAB-'+n:'SP-0001',origin,destination,cargo:k,units,aboard:0,service:'Standard',
    earliest:0,deadline:5400+n*600,pickupFeesCents:q.pickupFeesCents,rewardCents:q.rewardCents,returning:false,dedicated:false};
 });
 return {format:'star.rd/1',synthetic:true,seed:84127,network:net,vehicle,contracts,start:ids[0],now:0,
  services:net.nodes.map(n=>({node:n.id,available:true,seconds:66,feeCents:100*fee(n),included:true})),
  events:[],ledgerRefs:[]};
}
export function validate(d){
 assert(d?.format==='star.rd/1'&&d.synthetic===true&&Number.isSafeInteger(d.seed)&&num(d.seed,0,4294967295),'Envelope');
 const {nodes,edges,schemaVersion}=d.network;
 assert(schemaVersion===1&&nodes.length<=500&&edges.length<=20000&&num(d.now),'Network');
 const names=new Set(),pairs=new Set(),jobs=new Set();
 for(const n of nodes){
  assert(Number.isInteger(n.region)&&num(n.region)&&num(n.latitude,-90,90)&&num(n.longitude,-180,180)&&id(n.id)&&!names.has(n.id)&&['Extraction','Processing','Distribution'].includes(n.type),'Node');
  names.add(n.id);
  assert(Number.isInteger(n.landingBerths)&&num(n.landingBerths,0,100)&&Number.isInteger(n.storagePerCargo)&&num(n.storagePerCargo),'Storage');
  for(const [k,v] of Object.entries(n.inventory))assert(cargo(k)&&Number.isInteger(v)&&num(v,0,n.storagePerCargo),'Inventory');
 }
 assert(num(d.network.industryTick??0)&&num(d.network.worldSeconds??0),'Time');
 const services=new Set();
 for(const s of d.services){
  assert(names.has(s.node)&&!services.has(s.node)&&typeof s.available==='boolean'&&num(s.seconds)&&Number.isInteger(s.feeCents)&&num(s.feeCents)&&s.included===true,'Service');
  assert(s.feeCents===100*fee(nodes.find(n=>n.id===s.node)),'RequoteRequired');
  services.add(s.node);
 }
 assert(services.size===names.size&&names.has(d.start)&&id(d.vehicle.id)&&num(d.vehicle.massKg,.001)&&num(d.vehicle.volumeM3,.001),'Vehicle');
 for(const e of edges){
  const k=e.origin+'>'+e.destination;
  assert(typeof e.quantumEligible==='boolean'&&num(e.manualKm)&&!pairs.has(k)&&names.has(e.origin)&&names.has(e.destination)&&e.origin!==e.destination&&num(e.physicalKm,.001)&&num(e.travelSeconds,.001)&&num(e.handlingSeconds)&&num(e.operatingCostCents)&&Number.isInteger(e.operatingCostCents),'Edge');
  pairs.add(k);
 }
 assert(d.contracts.length>0&&d.contracts.length<=60,'ContractCount');
 for(const j of d.contracts){
  assert(id(j.contractId)&&!jobs.has(j.contractId)&&names.has(j.origin)&&names.has(j.destination)&&j.origin!==j.destination&&cargo(j.cargo),'Job');
  jobs.add(j.contractId);
  assert(Number.isInteger(j.units)&&num(j.units,1,10000)&&Number.isInteger(j.aboard)&&num(j.aboard,0,j.units)&&
   num(j.earliest)&&num(j.deadline)&&[j.pickupFeesCents,j.rewardCents].every(v=>Number.isInteger(v)&&num(v))&&typeof j.dedicated==='boolean'&&typeof j.returning==='boolean'&&(!j.returning||j.aboard===j.units),'Terms');
  assert(cfg.services.some(s=>s.id===j.service),'ServiceClass');
 }
 assert(Array.isArray(d.events)&&Array.isArray(d.ledgerRefs),'References');
 for(const event of d.events)assert(id(event.id)&&id(event.kind)&&num(event.time),'Event');
 for(const ref of d.ledgerRefs)assert(id(ref.id)&&jobs.has(ref.contractId),'LedgerRef');
 return d;
}
// The adapter never modifies the export. Only an explicitly selected induced subgraph is studied.
export function withNetwork(scenario,net,selected){
 const d=structuredClone(scenario);
 assert(net.schemaVersion===1&&Array.isArray(net.nodes)&&Array.isArray(net.edges),'NetworkV1');
 const keys=new Set(selected??[d.start,...d.contracts.flatMap(j=>[j.origin,j.destination])]);
 const nodes=net.nodes.filter(n=>keys.has(n.id));
 assert(nodes.length===keys.size,'MissingNode');
 d.network={...structuredClone(net),nodes:structuredClone(nodes),edges:net.edges.filter(e=>keys.has(e.origin)&&keys.has(e.destination)).map(e=>({...e})),
  npcShipments:(net.npcShipments??[]).filter(x=>keys.has(x.destination)&&keys.has(x.origin))};
 d.services=d.services.filter(s=>keys.has(s.node));
 for(const s of d.services){
  const n=nodes.find(n=>n.id===s.node);
  s.available=s.available&&n.landingBerths>0;
  s.seconds=0; // exported route already carries its own handling allowance
 }
 return validate(d);
}
