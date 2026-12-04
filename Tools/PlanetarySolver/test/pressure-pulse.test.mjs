import {test} from 'node:test';
import assert from 'node:assert/strict';
import {createPressurePulse,createPressurePulseModule,PlanetarySimulation,samplePressurePulse} from '../src/index.mjs';

const config={originM:[0,0,0],startS:1.0,reachM:10,speedMS:8,peakImpulseNS:180,medium:'air'};
const pulse=createPressurePulse(config);
const target=(id,pointM,centreM=pointM,transmission=1)=>({
    id,pointM,previousPointM:pointM,centreM,previousCentreM:centreM,transmission
});
const sample=(model,motion,fromS,toS)=>samplePressurePulse(model,{...motion,fromS,toS});
const close=(actual,expected)=>assert.ok(Math.abs(actual-expected)<1e-10,`${actual} ≠ ${expected}`);

test('pulse reaches near targets first and places the torque at the sampled contact',()=>{
    const near=sample(pulse,target('near',[4,0,0],[4,-1,0]),0,3);
    const far=sample(pulse,target('far',[8,0,0]),0,3);
    close(near.elapsedS,1.5);
    close(far.elapsedS,2);
    close(near.impulseNS[0],64.8);
    close(far.impulseNS[0],7.2);
    close(near.angularImpulseNMS[2],-64.8);
    assert.ok(near.impulseNS[0]/15>near.impulseNS[0]/45);
    assert.equal(sample(pulse,target('late',[11,0,0]),0,3),null);
});

test('moving target can cross the front between samples and end outside again',()=>{
    const moving={previousPointM:[-16,3,0],pointM:[16,3,0]};
    const hit=sample(pulse,moving,1,2.25);
    assert.ok(hit && hit.elapsedS>1 && hit.elapsedS<2.25);
    close(Math.hypot(...hit.pointM),8*(hit.elapsedS-1));
    assert.equal(sample(pulse,target('behind',[1,0,0]),1.2,1.4),null);
});

test('cover retains a zero-impulse contact and a vacuum never emits an air contact',()=>{
    const covered=sample(pulse,target('covered',[4,0,0],[4,0,0],0),1,2);
    assert.ok(covered && Math.hypot(...covered.impulseNS)===0);
    assert.equal(sample(createPressurePulse({...config,medium:'vacuum'}),target('test',[4,0,0]),1,2),null);
});

test('30 and 120 FPS playback and checkpoint restore each publish every target once',()=>{
    const make=()=>new PlanetarySimulation({initialState:{pulseTargets:[
        target('z',[4,0,0],[4,-1,0]),target('near',[4,0,0]),target('far',[8,0,0]),
    ]},modules:[createPressurePulseModule(pulse)]});
    const run=(model,startFrame,finishFrame,rate)=>{
        for(let i=startFrame+1;i<=finishFrame;i++)model.advance(i/rate-model.clock.elapsedS);
        return model.state.read('pulseContacts');
    };
    const a=run(make(),0,90,30),b=run(make(),0,360,120);
    assert.deepEqual(a,b);
    assert.deepEqual(a.map(hit=>hit.targetId),['near','z','far']);
    const partial=make();
    run(partial,0,216,120);
    const restored=make().restore(partial.snapshot());
    assert.deepEqual(run(restored,216,360,120),b);
});
