import {test} from 'node:test';
import assert from 'node:assert/strict';
import {AU,DAY,G,norm,sub,scale,createEphemeris,sphericalGravity,bodyFrameAt,sampleBodyEnvironment} from '../src/index.mjs';

const massKg=5.9722e24,radiusM=6378137,body={massKg,radiusM};
const spin={pole:[0,0,1],meridianDirection:[1,0,0],rateRadS:7.292115e-5,epochS:0,phaseRad:0};
const stationary={state:()=>({p:[0,0,0],v:[0,0,0]})};
const close=(a,b,tol)=>assert.ok(Math.abs(a-b)<=tol,a+' vs '+b);
test('gravity at surface, orbit and uniform-density interior',()=>{
    const g=G*massKg/radiusM**2;
    close(norm(sphericalGravity([radiusM,0,0],body)),g,1e-13);
    close(norm(sphericalGravity([0,2*radiusM,0],body)),g/4,1e-13);
    assert.equal(sphericalGravity([0,0,0],body),null);
    close(norm(sphericalGravity([radiusM/2,0,0],{...body,interior:'uniform-density'})),g/2,1e-13);
    assert.equal(norm(sphericalGravity([0,0,0],{...body,interior:'uniform-density'})),0);
});
test('equator/pole gravity and orthogonal Coriolis term',()=>{
    const setup={provider:stationary,body,spin,elapsedS:0};
    const equator=sampleBodyEnvironment({...setup,localPositionM:[radiusM,0,0],localVelocityMS:[0,100,0]});
    const pole=sampleBodyEnvironment({...setup,localPositionM:[0,0,radiusM]});
    close(norm(pole.staticEffectiveGravityMS2)-norm(equator.staticEffectiveGravityMS2),spin.rateRadS**2*radiusM,1e-12);
    close(equator.coriolisMS2[0],.01458423,1e-12);
    close(equator.inertialState.v[1],spin.rateRadS*radiusM+100,1e-9);
    close(norm(sub(equator.up,[1,0,0])),0,1e-12);
    assert.equal(sampleBodyEnvironment({...setup,provider:{state:()=>null},localPositionM:[radiusM,0,0]}),null);
});
test('same-clock spin and orbit with a tilted axis',()=>{
    const orbit={semiMajorM:AU,eccentricity:.03,inclinationRad:.03,ascendingNodeRad:0,
        argumentOfPeriapsisRad:0,meanAnomalyRad:0,epochS:0};
    const p=createEphemeris({demo:[{id:5,massKg:1.98847e30,inertialOrigin:true},{id:1,massKg,parentId:5,orbit}]});
    const tilted={...spin,pole:[0,.4,1]};
    const req={provider:p,dataset:'demo',bodyId:1,body,spin:tilted,localPositionM:[radiusM,0,0]};
    const time=67*DAY,r=sampleBodyEnvironment({...req,elapsedS:time}),dt=.25;
    const offset=t=>sub(sampleBodyEnvironment({...req,elapsedS:t}).inertialState.p,p.state('demo',1,t).p);
    const finiteDifference=scale(sub(offset(time+dt),offset(time-dt)),1/(2*dt));
    close(norm(sub(finiteDifference,sub(r.inertialState.v,r.centreVelocityMS))),0,.0003);
    const fixed=bodyFrameAt({p:[0,0,0],v:[0,0,0]},tilted,time);
    const next=bodyFrameAt({p:[0,0,0],v:[0,0,0]},tilted,time+2*Math.PI/spin.rateRadS);
    close(norm(sub(fixed.axes[0],next.axes[0])),0,1e-11);
});
