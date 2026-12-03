import {test} from 'node:test';
import assert from 'node:assert/strict';
import {
    AU,DAY,G,massFromDensity,luminosity,surfaceGravity,escapeSpeed,
    propagateElliptic,elementsFromState,createEphemeris,cross,norm,spinAboutZ,rotatingFrame,sub,
    radiativeBudget,orbitMeanFlux,transferRay,hydrostaticLayer,meanMolarMass,specificGasConstant,
    referencePressure,createThermalColumn,createZonalClimate,integrateGravity,gravityEnergy,metresFromCentimetres,centimetresFromMetres
} from '../src/index.mjs';

const close=(actual,expected,tol)=>assert.ok(Math.abs(actual-expected)<=tol,'got '+actual+', expected '+expected+' ± '+tol);
const solarMass=1.98847e30,solarPower=3.828e26,mu=G*solarMass;
const orbit={semiMajorM:AU,eccentricity:.4,inclinationRad:.57,ascendingNodeRad:.28,argumentOfPeriapsisRad:.92,meanAnomalyRad:0,epochS:0};

test('SI conversion, stellar luminosity and uniform-body benchmarks',()=>{
    assert.equal(metresFromCentimetres(centimetresFromMetres(AU)),AU);
    close(luminosity(6.957e8,5772),solarPower,solarPower*.0003);
    close(massFromDensity(6371000,5513),5.972e24,1e22);
    close(surfaceGravity(5.9722e24,6371000),9.82,.012);
    close(escapeSpeed(5.9722e24,6371000),11186,15);
});
test('elliptic propagation, conversion and invariants',()=>{
    const initial=propagateElliptic(orbit,mu,0);
    close(norm(initial.p),AU*.6,.001);
    close(norm(propagateElliptic(orbit,mu,initial.period/2).p),AU*1.4,.001);
    close(initial.period/DAY,365.25,.05);
    for(const ep of [0,.5,-5.3,1e4]){
        const sample=propagateElliptic(orbit,mu,ep*initial.period);
        close(norm(sample.v)**2/2-mu/norm(sample.p),-mu/(2*AU),1e-5);
        close(norm(cross(sample.p,sample.v)),Math.sqrt(mu*AU*(1-.4**2)),25);
        const reconstructed=propagateElliptic(elementsFromState(sample,mu,0),mu,0);
        close(norm(sub(sample.p,reconstructed.p)),0,.005);
        close(norm(sub(sample.v,reconstructed.v)),0,1e-7);
    }
    const e=.999999, narrow={...orbit,eccentricity:e,inclinationRad:0};
    close(norm(propagateElliptic(narrow,mu,0).p),AU*(1-e),.001);
    const retrograde={...orbit,eccentricity:0,inclinationRad:Math.PI};
    const circular=propagateElliptic(retrograde,mu,130);
    close(norm(sub(circular.p,propagateElliptic(elementsFromState(circular,mu,130),mu,130).p)),0,.005);
    assert.throws(()=>propagateElliptic({...orbit,eccentricity:1},mu,0));
});
test('parent-relative orbit, missing data and invalid hierarchy',()=>{
    const bodies=[{id:'star',massKg:solarMass,inertialOrigin:true},
        {id:'planet',parentId:'star',massKg:5.972e24,orbit},
        {id:'moon',parentId:'planet',massKg:0,orbit:{...orbit,semiMajorM:384400000,eccentricity:0}},
        {id:'unknown',parentId:'star'}];
    const e=createEphemeris({fixture:bodies});
    const p=e.state('fixture','planet',53900),m=e.state('fixture','moon',53900);
    close(norm(sub(p.p,m.p)),384400000,.01);
    assert.equal(e.state('fixture','unknown',0),null);
    assert.equal(e.trajectory('fixture','planet').length,193);
    assert.throws(()=>createEphemeris({bad:[{id:'a',parentId:'b'},{id:'b',parentId:'a'}]}));
});
test('rotating reference frame velocity matches finite-differenced position',()=>{
    const omega=7.292115e-5,origin=[1234,222,21],speed=[.51,2.1,3.8];
    const state={p:[6378137,10,40],v:[15,30,-15]};
    const frame=t=>spinAboutZ({originM:origin.map((v,i)=>v+t*speed[i]),originVelocityMS:speed,rateRadS:omega,elapsedS:t});
    const actual=frame(600).toInertial(state),dt=.01;
    const position=d=>frame(600+d).toInertial({...state,p:state.p.map((p,i)=>p+d*state.v[i])}).p;
    const diff=sub(position(dt),position(-dt)).map(v=>v/(2*dt));
    close(norm(sub(actual.v,diff)),0,2e-6);
    const back=frame(600).toLocal(actual);
    close(norm(sub(back.p,state.p)),0,2e-9);
    close(norm(sub(back.v,state.v)),0,2e-12);
    assert.throws(()=>rotatingFrame({originM:origin,originVelocityMS:speed,axes:[[1,0,0],[0,1,0],[0,0,-1]],omegaRadS:[0,0,0]}));
});
test('radiative inverse square, mean irradiance and slab composition',()=>{
    for(const a of [.25,.5,1,1.5,2,3,5,10]){
        const budget=radiativeBudget(solarPower,a*AU,.3);
        close(budget.incidentFlux*a*a,1361.17,.09);
        close(budget.equilibriumTemperatureK*Math.sqrt(a),254.6,.15);
    }
    const period=propagateElliptic(orbit,mu,0).period;
    let average=0;
    for(let i=0;i<4096;i++){
        const radius=norm(propagateElliptic(orbit,mu,(i+.5)*period/4096).p);
        average+=radiativeBudget(solarPower,radius,0).incidentFlux/4096;
    }
    close(average,orbitMeanFlux(solarPower,AU,.4),1e-8);
    close(transferRay(3,12,1,.37),transferRay(transferRay(3,12,.37,.37),12,.63,.37),1e-13);
    assert.equal(transferRay(3,12,0,0),3);
    assert.equal(transferRay(3,12,300,1e-6),12);
});
test('1976 US standard atmosphere at 11 and 20 km, ideal-gas constituent mixing',()=>{
    const args={basePressurePa:101325,baseTemperatureK:288.15,lapseKPerM:-.0065,gravityMS2:9.80665,gasConstant:287.05287,deltaAltitudeM:11000};
    const tropopause=hydrostaticLayer(args);
    close(tropopause.temperatureK,216.65,1e-9);
    close(tropopause.pressurePa,22632.1,.12);
    close(tropopause.densityKgM3,.36392,2e-5);
    const stratosphere=hydrostaticLayer({...args,basePressurePa:tropopause.pressurePa,baseTemperatureK:216.65,lapseKPerM:0,deltaAltitudeM:9000});
    close(stratosphere.pressurePa,5474.89,.1);
    const mixed=meanMolarMass([{moleFraction:.75,molarMassKgMol:.028},{moleFraction:.25,molarMassKgMol:.044}]);
    close(mixed,.032,1e-14);
    close(specificGasConstant(mixed),259.8269568,1e-6);
    close(referencePressure(4.01e17,1500000,2.12),30067.35,5);
    assert.throws(()=>hydrostaticLayer({...args,deltaAltitudeM:50000}));
});
test('coupled thermal layers conserve a common ledger and converge',()=>{
    const system=createThermalColumn({surfaceCapacity:2e6,airCapacity:2e5,columnKgM2:200,absorptionM2Kg:.004,heatExchange:1.5});
    const forcing=t=>({absorbedShortwave:225+24*Math.sin(t/80000),internalFlux:.2});
    const run=dt=>{
        let state={surfaceK:302,airK:230},residual=0;
        for(let t=0;t<400000;t+=dt){
            const r=system.step(state,t,dt,forcing);
            state=r.state;residual+=r.energyChangeJm2-r.integratedNetJm2;
            close(r.budget.netColumn,forcing(t+dt).absorbedShortwave+.2-r.budget.outgoingLongwave,1e-10);
        }
        close(residual,0,5e-5);
        return state.surfaceK;
    };
    const exact=run(25),coarse=run(20000),fine=run(10000);
    assert.ok(Math.abs(coarse-exact)>Math.abs(fine-exact)*10);
    const gray=createThermalColumn({surfaceCapacity:1e6,airCapacity:3e5,columnKgM2:1,absorptionM2Kg:1000,heatExchange:0});
    const targetAir=(240/5.670374419e-8)**.25;
    const b=gray.budget({airK:targetAir,surfaceK:targetAir*2**.25},{absorbedShortwave:240});
    close(b.airNet,0,1e-10);close(b.surfaceNet,0,1e-10);
});
test('N-body solver approaches the independent exact circular binary orbit',()=>{
    const m=1e24,r=2e8,omega=Math.sqrt(2*G*m/r**3),period=2*Math.PI/omega;
    const initial=[{massKg:m,p:[-r/2,0,0],v:[0,-r*omega/2,0]},{massKg:m,p:[r/2,0,0],v:[0,r*omega/2,0]}];
    const compute=steps=>integrateGravity(initial,period/steps,steps);
    const a=compute(256),b=compute(512);
    assert.ok(norm(sub(a[0].p,initial[0].p))>3.9*norm(sub(b[0].p,initial[0].p)));
    close((gravityEnergy(b)-gravityEnergy(initial))/gravityEnergy(initial),0,1e-8);
    const back=integrateGravity(b,-period/512,512);
    close(norm(sub(back[0].p,initial[0].p)),0,1e-5);
});

test('latitude transport is conservative, smooths gradients and rejects unstable steps',()=>{
    const options={surfaceCapacity:2e6,airCapacity:2e5,columnKgM2:200,absorptionM2Kg:.004,heatExchange:1.5,cellCount:20};
    const initial=Array.from({length:20},(_,i)=>({surfaceK:270+30*Math.cos((i-9.5)*Math.PI/20),airK:230}));
    const forcing=x=>({absorbedShortwave:290-105*x*x,internalFlux:.2});
    const calculate=transport=>{
        const solver=createZonalClimate({...options,transportWm2K:transport});
        let state=initial;
        for(let t=0;t<400000;t+=4000){
            const r=solver.step(state,t,4000,forcing);
            close(r.residualJm2,0,3e-7);
            state=r.state;
        }
        return state[9].surfaceK-state[0].surfaceK;
    };
    assert.ok(calculate(1.3)<calculate(0));
    const solver=createZonalClimate({...options,transportWm2K:1.3});
    assert.throws(()=>solver.step(initial,0,3*solver.maxTransportStep,forcing));
});
