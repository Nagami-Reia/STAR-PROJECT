import {readFileSync,writeFileSync} from 'node:fs';
import {strict as assert} from 'node:assert';
import {elementsFromState,propagateElliptic,rotatingFrame,norm,sub,DAY} from '../src/index.mjs';

const fixture=JSON.parse(readFileSync(new URL('../test/fixtures/jpl-de421.json',import.meta.url),'utf8'));
// DE440-system GM constants, converted from km³/s². Using them with DE421 samples is an explicit approximation.
const sunMu=132712440041.279419e9;
const massMu={'1':22031.868551e9,'3':403503.235502e9,'4':42828.375816e9,'5':126712764.1e9};
const toleranceFraction=5e-5;
const trajectories=fixture.trajectories.map(({targetId,name,samples})=>{
    const mu=sunMu+massMu[targetId];
    const ellipse=elementsFromState(samples[0],mu,0);
    const errors=samples.map(reference=>{
        const predicted=propagateElliptic(ellipse,mu,reference.elapsedS);
        return {day:reference.elapsedS/DAY,positionM:norm(sub(predicted.p,reference.p)),
            speedVectorMS:norm(sub(predicted.v,reference.v))};
    });
    const maximumPositionM=Math.max(...errors.map(e=>e.positionM));
    const maximumVelocityMS=Math.max(...errors.map(e=>e.speedVectorMS));
    assert.ok(errors[0].positionM<.002 && errors[0].speedVectorMS<1e-8,name+' state round trip');
    assert.ok(maximumPositionM<norm(samples[0].p)*toleranceFraction,name+' 30-day position tolerance: '+maximumPositionM);
    assert.ok(maximumVelocityMS<norm(samples[0].v)*toleranceFraction,name+' 30-day velocity tolerance: '+maximumVelocityMS);
    return {targetId,name,maximumPositionM,maximumVelocityMS,errors};
});
const frames=fixture.frames.map(({frame,local,inertial,elapsedS})=>{
    const converter=rotatingFrame(frame);
    const actual=converter.toInertial(local),back=converter.toLocal(inertial);
    const forPos=norm(sub(actual.p,inertial.p)),forVel=norm(sub(actual.v,inertial.v));
    const invPos=norm(sub(back.p,local.p)),invVel=norm(sub(back.v,local.v));
    assert.ok(Math.max(forPos,invPos)<1e-4);
    assert.ok(Math.max(forVel,invVel)<1e-9);
    return {elapsedS,forwardPositionM:forPos,forwardVelocityMS:forVel,inversePositionM:invPos,inverseVelocityMS:invVel};
});
const result={source:fixture.provenance,trajectories,frames};
if(process.argv.includes('--write'))writeFileSync(new URL('./jpl-errors.json',import.meta.url),JSON.stringify(result,null,2)+'\n');
console.log(JSON.stringify({trajectories:trajectories.map(({errors,...other})=>other),frames},null,2));


