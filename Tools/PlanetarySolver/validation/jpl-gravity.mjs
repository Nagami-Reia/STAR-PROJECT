import {readFileSync,writeFileSync} from 'node:fs';
import {strict as assert} from 'node:assert';
import {DAY,G,integrateGravity,norm,sub} from '../src/index.mjs';

const fixture=JSON.parse(readFileSync(new URL('../test/fixtures/jpl-de421.json',import.meta.url),'utf8'));
// NASA/JPL gm_de440.tpc. Units km³/s² by body ID, Sun included first.
const mu=[1.3271244004127942e11,22031.8685514,324858.592,403503.23562548019,42828.375815756102,
    126712764.09999998,37940584.841799997,5794556.3999999985,6836527.100580399,975.5];
const ids=['10','1','2','3','4','5','6','7','8','9'];
const controls=[3600,900,300,90];
const endpoints=controls.map(stepS=>{
    let bodies=ids.map((id,i)=>({...fixture.gravityInitial[id],massKg:mu[i]*1e9/G}));
    const samples=[];
    let elapsedS=0;
    for(const to of fixture.trajectories[0].samples){
        if(to.elapsedS===0)continue;
        bodies=integrateGravity(bodies,stepS,(to.elapsedS-elapsedS)/stepS);
        elapsedS=to.elapsedS;
        for(const target of fixture.trajectories){
            const reference=target.samples.find(s=>s.elapsedS===elapsedS);
            const body=bodies[ids.indexOf(target.targetId)],sun=bodies[0];
            const position=sub(body.p,sun.p);
            samples.push({day:elapsedS/DAY,name:target.name,_prediction:position,positionM:norm(sub(position,reference.p)),
                velocityMS:norm(sub(sub(body.v,sun.v),reference.v))});
        }
    }
    return {stepS,samples,maxPositionM:Math.max(...samples.map(s=>s.positionM)),
        maxVelocityMS:Math.max(...samples.map(s=>s.velocityMS))};
});
const finest=endpoints.at(-1);
for (const run of endpoints) {
    run.maxDifferenceFrom90sM=Math.max(...run.samples.map((row,i)=>norm(sub(row._prediction,finest.samples[i]._prediction))));
}
for(const run of endpoints) for(const row of run.samples) delete row._prediction;
assert.ok(endpoints[0].maxDifferenceFrom90sM > endpoints[1].maxDifferenceFrom90sM*8);
assert.ok(endpoints[1].maxDifferenceFrom90sM > endpoints[2].maxDifferenceFrom90sM*5);
assert.ok(finest.maxPositionM<20000,'Exploratory 30-day Newtonian model envelope');
if(process.argv.includes('--write'))writeFileSync(new URL('./jpl-gravity-errors.json',import.meta.url),JSON.stringify(endpoints,null,2)+'\n');
console.log(endpoints.map(({samples,...row})=>row));
