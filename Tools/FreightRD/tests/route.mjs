import {fixture} from '../base/core.mjs';
import {optimize,insert} from '../route/lab.mjs';
import {writeFileSync} from 'node:fs';
import assert from 'node:assert/strict';
const rows=[],large=[];
for(let i=0;i<20;i++){
 const d=fixture();d.seed+=i;d.contracts.length=2+i%3;
 d.vehicle.massKg=[120,180,750,270][i%4];
 d.network.edges.forEach((e,k)=>{e.operatingCostCents+=((k+2)*(i+13)*643)%6000;e.travelSeconds+=k*i});
 d.contracts[0].earliest=i*35;
 const {results}=optimize(d),exact=results.at(-1);
 assert.equal(exact.algorithm,'Exact');assert.equal(exact.code,'OK');
 for(const r of results){
   if(r.code==='OK'){
    assert(r.score>=exact.score-.001);
    const loaded=new Set();
    for(const s of r.stops){
     assert(s.kgAfter<=d.vehicle.massKg&&s.m3After<=d.vehicle.volumeM3);
     if(s.kind==='pickup')loaded.add(s.contractId);else assert(loaded.delete(s.contractId));
    }assert(!loaded.size);
   }
   rows.push({i,algorithm:r.algorithm,code:r.code,score:r.score,ms:r.runtimeMs,gap:r.score===undefined?null:(r.score-exact.score)/exact.score});
 }
}
for(const count of [10,30,60]){
 const d=fixture(),base=d.contracts;
 d.contracts=Array.from({length:count},(_,i)=>({...base[i%4],contractId:'job'+i,deadline:1e6}));
 const {results,best}=optimize(d,{budget:1500});assert(best&&best.stops.length===2*count);
 large.push({count,runs:results.map(({algorithm,runtimeMs,score,code})=>({algorithm,runtimeMs,score,code}))});
}
const d=fixture(),extra=d.contracts.pop();d.contracts[0].aboard=1;d.now=200;
const change=insert(d,extra);assert(change.acceptedForStudy);assert.equal(change.after.best.stops.find(s=>s.contractId==='SP-0001'&&s.kind==='pickup').units,1);
const r=fixture();r.contracts.length=1;
r.contracts[0].returning=true;r.contracts[0].aboard=2;r.start=r.contracts[0].destination;
assert.equal(optimize(r).best.stops[0].kind,'return');
for(const edit of [d=>d.vehicle.volumeM3=.01,d=>d.vehicle.massKg=1,d=>d.network.edges=[],d=>d.contracts[0].deadline=1]){
 const x=fixture();edit(x);assert(!optimize(x).best);
}
const ex=fixture();ex.contracts[0].dedicated=true;
const dedicated=optimize(ex).best;assert(dedicated);
assert.equal(dedicated.stops.find(s=>s.contractId==='SP-0001'&&s.kind==='pickup').kgAfter,60);
const same=fixture();assert.deepEqual(optimize(same).best.stops,optimize(same).best.stops);
const summary={};
for(const algorithm of new Set(rows.map(r=>r.algorithm))){
 const a=rows.filter(r=>r.algorithm===algorithm&&r.code==='OK'),times=a.map(x=>x.ms).sort((a,b)=>a-b);
 summary[algorithm]={valid:a.length,meanGap:a.reduce((v,x)=>v+x.gap,0)/a.length,p50:times[Math.ceil(a.length*.5)-1],p95:times[Math.ceil(a.length*.95)-1]};
}
console.log(summary,large.at(-1));if(process.argv.includes('--write'))writeFileSync('route/benchmark.json',JSON.stringify({rows,large,summary},null,2));
