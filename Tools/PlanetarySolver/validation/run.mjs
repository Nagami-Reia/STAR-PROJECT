import {writeFileSync} from 'node:fs';
import {AU,G,DAY,norm,sub,integrateGravity,gravityEnergy,radiativeBudget,
    hydrostaticLayer,createThermalColumn,createZonalClimate} from '../src/index.mjs';

const p11=hydrostaticLayer({basePressurePa:101325,baseTemperatureK:288.15,lapseKPerM:-.0065,
    gravityMS2:9.80665,gasConstant:287.05287,deltaAltitudeM:11000});
const p20=hydrostaticLayer({basePressurePa:p11.pressurePa,baseTemperatureK:p11.temperatureK,lapseKPerM:0,
    gravityMS2:9.80665,gasConstant:287.05287,deltaAltitudeM:9000});
const m=1e24,r=2e8,omega=Math.sqrt(2*G*m/r**3),period=2*Math.PI/omega;
const binary=[{massKg:m,p:[-r/2,0,0],v:[0,-r*omega/2,0]},{massKg:m,p:[r/2,0,0],v:[0,r*omega/2,0]}];
const binarySteps=[256,512,1024,2048].map(steps=>{
    const s=integrateGravity(binary,period/steps,steps);
    return {steps,stepS:period/steps,positionErrorM:norm(sub(s[0].p,binary[0].p)),
        relativeEnergyError:(gravityEnergy(s)-gravityEnergy(binary))/Math.abs(gravityEnergy(binary))};
});
const columnConfig={surfaceCapacity:2e6,airCapacity:2e5,columnKgM2:200,absorptionM2Kg:.004,heatExchange:1.5};
const column=createThermalColumn(columnConfig);
const forcing=t=>({absorbedShortwave:225+24*Math.sin(t/80000),internalFlux:.2});
function runThermal(stepS){
    let state={surfaceK:302,airK:230},residualJm2=0;
    for(let time=0;time<400000;time+=stepS){
        const r=column.step(state,time,stepS,forcing);
        state=r.state;
        residualJm2+=r.energyChangeJm2-r.integratedNetJm2;
    }
    return {stepS,...state,residualJm2};
}
const thermalReference=runThermal(25);
const thermal=[20000,10000,5000].map(stepS=>{
    const row=runThermal(stepS);
    return {...row,surfaceErrorK:Math.abs(row.surfaceK-thermalReference.surfaceK)};
});
let zonalResidual=0;
const zonal=createZonalClimate({...columnConfig,cellCount:20,transportWm2K:1.3});
let field=zonal.x.map(x=>({surfaceK:265+24*(1-x*x),airK:225}));
for(let t=0;t<30*DAY;t+=1800){
    const sample=zonal.step(field,t,1800,x=>({absorbedShortwave:290-105*x*x,internalFlux:.2}));
    field=sample.state;
    zonalResidual=Math.max(zonalResidual,Math.abs(sample.residualJm2));
}
const tables={
    node:process.version,
    standardAtmosphere:[
        {altitudeM:11000,temperatureK:p11.temperatureK,pressurePa:p11.pressurePa,referencePa:22632.1,pressureErrorPa:p11.pressurePa-22632.1},
        {altitudeM:20000,temperatureK:p20.temperatureK,pressurePa:p20.pressurePa,referencePa:5474.89,pressureErrorPa:p20.pressurePa-5474.89}
    ],
    circularSolarForcing:[.25,.5,1,1.5,2,3,5,10].map(distanceAU=>({distanceAU,...radiativeBudget(3.828e26,distanceAU*AU,.3)})),
    binarySteps,thermalReference,thermal,
    zonal:{days:30,cells:20,stepS:1800,maxLedgerResidualJm2:zonalResidual,surfaceRangeK:[
        Math.min(...field.map(x=>x.surfaceK)),Math.max(...field.map(x=>x.surfaceK))]}
};
writeFileSync(new URL('./results.json',import.meta.url),JSON.stringify(tables,null,2)+'\n');
console.log(JSON.stringify({standardAtmosphere:tables.standardAtmosphere,binarySteps,thermal,zonal:tables.zonal},null,2));
