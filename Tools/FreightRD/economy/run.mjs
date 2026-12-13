import {region,career,dist,competition} from './lab.mjs';
import {strategies} from '../../EconomyLab/simulation.mjs';
import {writeFileSync} from 'node:fs';
const industry=[],players=[];
for(const days of [30,365,3650])for(const [npc,shock] of [[2,false],[2,true],[0,false],[6,false]]){
 const r=region({days,npc,shock});industry.push(r);console.log(days,npc,shock,r.shortage,r.recovered,r.runtimeMs);
}
for(const [strategy,scale=1,rate=0,premium=1] of [...Object.keys(strategies).map(x=>[x]),['Experienced',.5],['Experienced',1.5,35],['Experienced',1,35],['Experienced',1,0,.8],['Experienced',1,0,1.2]]){
 const runs=Array.from({length:10},(_,i)=>career({strategy,seed:84127+i,scale,rate,premium}));
 const hourly=dist(runs.map(r=>r.perHour));
 players.push({strategy,scale,rate,premium,hourly,runs});console.log(strategy,scale,rate,premium,hourly);
}
writeFileSync('economy/experiments.json',JSON.stringify({competition:[false,true].flatMap(n=>[0,30,60,120].map(t=>competition(n,t))),industry,players},null,1));
