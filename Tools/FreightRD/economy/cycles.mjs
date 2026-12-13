// Enumerate directed simple cycles on the three-node reference fixture.
// Compare operating cost only. A job reward cannot recur without fresh authority.
import {network} from '../base/core.mjs';
import {readFileSync,writeFileSync} from 'node:fs';
const net=network(),cycles=[];
for(const {id:start} of net.nodes){
 function walk(path,cost,time){
  for(const e of net.edges.filter(e=>e.origin===path.at(-1))){
   const c=cost+e.operatingCostCents,t=time+e.travelSeconds;
   if(e.destination===start)cycles.push({path:[...path,start],costCents:c,seconds:t});
   else if(!path.includes(e.destination)&&e.destination>start)walk([...path,e.destination],c,t);
  }
 }
 walk([start],0,0);
}
const exp=JSON.parse(readFileSync('economy/experiments.json'));
const methods=exp.players.map(p=>{
 const leaders={};
 for(const run of p.runs){const key=run.ranks[0].lane;leaders[key]=(leaders[key]||0)+1}
 return {strategy:p.strategy,rate:p.rate,scale:p.scale,premium:p.premium,leaders,
  zeroTimeGain:p.runs.reduce((n,x)=>n+x.zeroTimeGain,0),
  positive:p.runs.reduce((n,x)=>n+x.positive,0),hourly:p.hourly};
});
writeFileSync('economy/cycles.json',JSON.stringify({synthetic:true,cycles,methods},null,2));
console.log(cycles.length,'simple cycles, minimum cost cents',Math.min(...cycles.map(x=>x.costCents)));
