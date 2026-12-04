import {test} from 'node:test';
import assert from 'node:assert/strict';
import {TAU,createRigidRotation,createAxisAdapter,norm,sub,dot,scale,surfaceIllumination,dailyMeanFlux,
    interceptedPowerNumerical,surfaceVelocity,centrifugalAcceleration,coriolisAcceleration,effectiveGravity,
    PlanetarySimulation} from '../src/index.mjs';

const close=(actual,expected,tolerance=1e-10)=>assert.ok(Math.abs(actual-expected)<=tolerance,`got ${actual}, expected ${expected} ± ${tolerance}`);
const vectorClose=(actual,expected,tolerance=1e-10)=>close(norm(sub(actual,expected)),0,tolerance);

test('analytic rigid rotation handles period, negative time, retrograde and long duration',()=>{
    const pro=createRigidRotation({periodS:100,phaseAtEpochRad:.3});
    close(pro.phase(100),.3,1e-14);close(pro.phase(-25),(.3-TAU/4+TAU)%TAU,1e-14);
    vectorClose(pro.at(25).bodyToInertial([1,0,0]),[Math.cos(.3+TAU/4),Math.sin(.3+TAU/4),0]);
    const retro=createRigidRotation({periodS:100,sense:-1});
    vectorClose(retro.at(25).bodyToInertial([1,0,0]),[0,-1,0],2e-15);
    close(Math.hypot(...pro.orientation(100*1e12+12.5)),1,2e-15);
    close(pro.phase(100*1e12+12.5),pro.phase(12.5),1e-12);
});

test('arbitrary-axis body/inertial state transforms round-trip with rotational velocity',()=>{
    const model=createRigidRotation({periodS:7200,axisInertial:[1,2,3],phaseAtEpochRad:.7});
    const local={positionM:[2e6,-3e5,8e5],velocityMS:[12,-4,9],originM:[8e8,-1e8,5e7],originVelocityMS:[3,4,5]};
    const inertial=model.transformStateToInertial(local,1234,local);
    const back=model.transformStateToBody(inertial,1234,local);
    vectorClose(back.positionM,local.positionM,3e-7);vectorClose(back.velocityMS,local.velocityMS,3e-10);
    const dt=.001,context=d=>({...local,originM:local.originM.map((x,i)=>x+d*local.originVelocityMS[i])});
    const a=model.transformStateToInertial({...local,positionM:local.positionM.map((x,i)=>x-dt*local.velocityMS[i])},1234-dt,context(-dt)).positionM;
    const b=model.transformStateToInertial({...local,positionM:local.positionM.map((x,i)=>x+dt*local.velocityMS[i])},1234+dt,context(dt)).positionM;
    vectorClose(inertial.velocityMS,b.map((x,i)=>(x-a[i])/(2*dt)),2e-4);
});

test('explicit axis adapter converts SI positions without assuming game mapping',()=>{
    const ue=createAxisAdapter({name:'UE-example',handedness:'left',targetUnitsPerMetre:100,rows:[[1,0,0],[0,-1,0],[0,0,1]]});
    assert.deepEqual(ue.positionMetres([1,2,3]),[100,-200,300]);
    vectorClose(ue.metresFromPosition([100,-200,300]),[1,2,3]);
    assert.throws(()=>createAxisAdapter({targetUnitsPerMetre:100,handedness:'left',rows:[[1,0,0],[1,0,0],[0,0,1]]}));
});

test('illumination resolves substellar, antistellar, terminator and local solar time',()=>{
    const rotation=createRigidRotation({periodS:86400});
    const sample=(lat,lon)=>surfaceIllumination({rotation,timeS:0,starDirectionInertial:[1,0,0],incidentFluxWm2:1000,latitudeRad:lat,longitudeRad:lon});
    const substellar=sample(0,0),anti=sample(0,Math.PI),terminator=sample(0,Math.PI/2);
    close(substellar.localIncidentFluxWm2,1000);close(substellar.localSolarTimeHours,12);assert.equal(substellar.isDay,true);
    close(anti.localIncidentFluxWm2,0);close(anti.localSolarTimeHours,0);assert.equal(anti.isDay,false);
    close(terminator.cosZenith,0,1e-15);close(terminator.localSolarTimeHours,18);
    close(sample(Math.PI/2,0).localIncidentFluxWm2,0,1e-12);
    close(sample(0,0).dailyMeanFluxWm2,1000/Math.PI,1e-12);
    close(dailyMeanFlux(1000,Math.PI/2,Math.PI/6),500,1e-12);
});

test('numerical sphere interception approaches pi R squared S',()=>{
    const radius=2.3e6,flux=731,actual=interceptedPowerNumerical({radiusM:radius,incidentFluxWm2:flux,samples:100000});
    close(actual,Math.PI*radius**2*flux,actual*3e-5);
});

test('rotating-frame dynamics have expected axes, signs and effective gravity',()=>{
    const omega=[0,0,2],r=[3,0,5];
    vectorClose(surfaceVelocity(omega,r),[0,6,0]);
    vectorClose(centrifugalAcceleration(omega,r),[12,0,0]);
    vectorClose(centrifugalAcceleration(omega,[0,0,5]),[0,0,0]);
    vectorClose(coriolisAcceleration(omega,[1,0,0]),[0,-4,0]);
    vectorClose(effectiveGravity([-9,0,0],omega,r),[3,0,0]);
});

test('multirate scheduler is deterministic across snapshot and restore',()=>{
    const make=()=>new PlanetarySimulation({initialState:{count:{fast:0,slow:0}},modules:[
        {id:'fast',intervalS:2,priority:0,owns:['count.fast'],update:({state})=>state.mutate('count',x=>({...x,fast:x.fast+1}))},
        {id:'slow',intervalS:5,priority:1,owns:['count.slow'],update:({state})=>state.mutate('count',x=>({...x,slow:x.slow+1}))}
    ]});
    const uninterrupted=make();uninterrupted.advance(20);
    const split=make();split.advance(7);const snapshot=split.snapshot();split.advance(13);
    assert.deepEqual(split.state.read(),uninterrupted.state.read());
    const replay=make().restore(snapshot);replay.advance(13);
    assert.deepEqual(replay.snapshot(),split.snapshot());
    assert.deepEqual(split.state.read('count'),{fast:10,slow:4});
});

test('registry rejects competing ownership',()=>{
    assert.throws(()=>new PlanetarySimulation({modules:[
        {id:'a',intervalS:1,owns:['temperature'],update(){}},{id:'b',intervalS:1,owns:['temperature'],update(){}}
    ]}));
    assert.throws(()=>new PlanetarySimulation({modules:[{id:'missing',intervalS:1,requires:['star'],update(){}}]}),/missing input/);
    assert.throws(()=>new PlanetarySimulation({modules:[
        {id:'a',intervalS:1,requires:['b'],owns:['a'],update(){}},{id:'b',intervalS:1,requires:['a'],owns:['b'],update(){}}
    ]}),/cycle/);
});
