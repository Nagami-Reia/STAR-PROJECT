import {btn,control,field,table,gauge,section,stats,bars,route,notice,line,esc} from './components.mjs';
import {gallery} from './show.mjs';
const $=id=>document.getElementById(id);
const {kind,scenario}=await fetch('/init').then(r=>r.json());
let context=structuredClone(scenario),last,imported;
const money=n=>Number.isFinite(n)?(n/100).toFixed(2):'—',pc=n=>(100*n).toFixed(1)+'%', val=k=>$(k)?.value;
const strategies=['Experienced','Beginner','Conservative','Profit Maximizer','Batch Delivery','Exploration-Oriented','Random Selection'];
function save(x,format='json'){
 const a=document.createElement('a');
 a.href=URL.createObjectURL(new Blob([format==='json'?JSON.stringify(x,null,2):x],{type:'text/plain'}));
 a.download=kind+'.'+format;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
}
function schedule(p){
 return stats([['Net · CR',money(p.netCents),'Projected'],['Revenue · CR',money(p.rewardCents),'Gross quotes'],['Costs · CR',money(p.costCents),'Travel + pickup'],['CR / hour',money(p.perHourCents),'World time'],['Empty distance',pc(p.emptyRate),p.km+' km total'],['Capacity',pc(p.utilization),'Distance weighted']])+
 section('Stop sequence · '+p.algorithm,route(p.stops))+
 section('Cargo manifest · '+p.seconds+' s',table(['Contract','Waypoint','Action','Units','ETA s','End s','kg','m³','Slack s'],p.stops.map(s=>[s.contractId,s.point,s.kind,s.units,s.arrival,s.departure,s.kgAfter,s.m3After,s.kind==='pickup'?'—':s.slack])));
}
function comparison(x){
 return section('Solver comparison · ◆ Pareto',table(['Method','Status','Score','km','Time s','Net CR','Empty','At risk','CPU* ms'],x.results.map(r=>[r.algorithm+(r.pareto?' ◆':''),r.code,r.score?.toFixed(1),r.km,r.seconds,money(r.netCents),r.code==='OK'?pc(r.emptyRate):'—',r.atRisk,r.runtimeMs.toFixed(3)]))+'<small>* Solver elapsed time including seed stages. Lower score is better.</small>');
}
function documents(x){
 return section('Service records · simulated',table(['Request','Result','Node','Bay','Start s','Wait s','End s','Handling CR','Posted'],x.receipts.map(r=>[r.key,r.code,r.node,r.bay===undefined?'—':r.bay+1,r.start,r.wait,r.end,money(r.handlingCents),'No'])));
}
function render(x){
 if(kind==='route'){
  $('view').innerHTML=comparison(x)+(x.best?(x.incrementCents!=null?notice('Last job insertion · Δ net '+money(x.incrementCents)+' CR'):'')+
    control('method','Inspect plan',x.results.filter(r=>r.code==='OK').map(r=>[r.algorithm,r.algorithm]))+'<div id="plan"></div>':notice('No feasible sequence. Inspect status and constraints.','error'));
  if(x.best){$('method').value=x.best.algorithm;$('method').onchange=()=>{$('plan').innerHTML=schedule(x.results.find(r=>r.algorithm===val('method')))};$('method').onchange()}
 }
 if(kind==='facility'){
  const ok=x.receipts.filter(r=>r.code==='Scheduled');
  $('view').innerHTML=stats([['Bookings',ok.length,'Synthetic requests'],['Rejected',x.receipts.length-ok.length,'No inventory changes'],['Max wait · s',Math.max(...ok.map(r=>r.wait),0),'FIFO'],['Posted · CR','0.00','Reference only']])+
   section('Facility capabilities',table(['Node','Type','Bays','Storage / cargo','Service s','Fee CR · included','Access'],x.services.map(s=>{const n=x.scenario.network.nodes.find(n=>n.id===s.node);return [n.id,n.type,n.landingBerths,n.storagePerCargo,s.seconds,money(s.feeCents),s.available?'Available':'Closed']})))+documents(x);
 }
 if(kind==='economy'){
  const c=x.career;
  $('view').innerHTML=stats([['Mean unmet units',x.shortage.toFixed(2),x.days+' world days'],['NPC dispatched',x.departures,'Units'],['Open offers',x.competition.counts.Available??0,'Separate fixture · 60 s'],['Net CR/h',money(c.perHour),'Career simulator'],['Capital growth',c.positive+' / 20','Closing > starting'],['Runtime ms',(x.runtimeMs+c.runtimeMs).toFixed(0),'Industry + career']])+
  (x.strategy?notice('Imported plan · '+money(x.strategy.projectedNetCents)+' CR projected. Separate from careers.'):'')+
  section('Unmet units · daily observations',line(x.trace)+table(['Day','Shortage','Supply lanes','NPC in transit'],x.trace.slice(-6).map(r=>[r.day,r.need,r.lanes,r.inTransit])))+
  section('Career ending capital · CR',bars(Object.entries(c.cash).map(([k,v])=>[k,+money(v)])))+
  section('Route comparison · synthetic',table(['Lane','Attempts','CR/h'],c.ranks.map(r=>[r.lane,r.count,money(r.perHour)])))+
  section('Service risk · totals',table(['Service','Sample','Reward CR','Delay CR','Damage CR'],Object.entries(c.risks).map(([k,r])=>[k,r.count,money(r.reward),money(r.delay),money(r.damage)])));
 }
 if(kind==='demo'){
  $('view').innerHTML=notice('Demand → capabilities → imported contracts → provisional plan ('+x.initialSeconds+' s) → service timing → simulated execution → projected impact → dashboard')+
   schedule(x.plan)+documents(x.facility)+section('Demand impact · no inventory writes',table(['Node','Cargo','Before','After'],x.impact.filter(r=>r.before!==r.after).map(r=>[r.node,r.cargo,r.before,r.after])))+comparison(x);
 }
}
async function run(){
 $('run').disabled=true;$('status').innerHTML=notice('Running locally…');$('view').innerHTML='';last=null;
 try{
  const d=structuredClone(context);
  if($('kg'))d.vehicle.massKg=+val('kg');
  if($('jobs'))d.contracts=d.contracts.slice(0,+val('jobs'));
  if($('seed'))d.seed=+val('seed');
  if(val('leg')==='transit'){d.contracts[0].aboard=d.contracts[0].units;d.now=120}
  const args={scenario:d,mode:val('mode'),strategy:val('strategy'),shock:val('shock')==='on',dynamic:val('leg')==='insert',outage:val('outage')==='on',plan:imported};
  for(const key of ['seconds','empty','time','budget','days','scale','npc','premium','rate','count'])if($(key)&&val(key)!=='')args[key]=+val(key);
  const r=await fetch('/run',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(args)});
  const x=await r.json();if(!r.ok)throw Error(x.error);
  render(x);last=x;$('status').innerHTML='';
 }catch(e){$('status').innerHTML=notice(e.message,'error')}finally{$('run').disabled=false}
}
if(kind==='design')gallery($);
else{
 $('title').textContent={route:'Freight route optimizer',facility:'Facility operations',economy:'Economy balance',demo:'Meridian freight · integrated replay'}[kind];
 $('tools').innerHTML=btn('reset','Reset')+btn('export','Export JSON')+(kind==='route'?btn('csv','CSV'):'');
 function controls(){
 const switches=[['off','Off'],['on','On']];
 const inputs={
 route:field('jobs','Contracts',context.contracts.length,1,60)+field('kg','Capacity kg',context.vehicle.massKg)+field('empty','Empty ¢ / km',5)+field('time','Time ¢ / s',1)+field('budget','Evaluations',600)+control('leg','Scenario',[['base','Joint plan'],['insert','Insert last order'],['transit','First load aboard']]),
 facility:field('count','Requests',4,1,1000)+control('mode','Terminal test',[['normal','Loading'],['storage','Temporary storage'],['unparked','Not parked'],['outage','Service outage'],['orbital','Unbound station']]),
 economy:control('days','World days',[30,365,3650].map(x=>[x,x]))+field('seed','Seed',context.seed)+field('npc','NPC units',2)+control('shock','Interruption',switches)+control('strategy','Player strategy',strategies.map(x=>[x,x]))+field('scale','Capacity ×',1)+field('rate','Vessel cost CR',0)+field('premium','Premium ×',1),
 demo:control('outage','Claim outage',switches)+field('kg','Capacity kg',context.vehicle.massKg)};
 $('controls').innerHTML='<fieldset>'+inputs[kind]+field('seconds','Service s · override','')+'<label>Import JSON<input id="file" type="file" accept=".json"></label>'+btn('run','Run simulation','primary')+'</fieldset>';
 $('run').onclick=run;
 $('file').onchange=async e=>{
  try{const x=JSON.parse(await e.target.files[0].text());const d=x.scenario??x;
   if(d.format!=='star.rd/1'||!Array.isArray(d.contracts)||!Number.isFinite(d.vehicle?.massKg)||!Number.isInteger(d.seed))throw Error('Expected star.rd/1');
   context=d;imported=kind==='economy'?x.best??x.plan:null;controls();run();
  }catch(e){$('status').innerHTML=notice(e.message,'error')}
 };
 }
 $('reset').onclick=()=>{context=structuredClone(scenario);imported=null;controls();run()};
 $('export').onclick=()=>last&&save(last);
 if($('csv'))$('csv').onclick=()=>last&&save(['algorithm,code,km,seconds,rewardCents,costCents,netCents,perHourCents,emptyRate,utilization,atRisk,runtimeMs',...last.results.map(r=>[r.algorithm,r.code,r.km,r.seconds,r.rewardCents,r.costCents,r.netCents,r.perHourCents,r.emptyRate,r.utilization,r.atRisk,r.runtimeMs].join(','))].join('\n'),'csv');
 controls();run();
}
