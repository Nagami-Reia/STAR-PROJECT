import {readFileSync,writeFileSync} from 'node:fs';
import {createRigidRotation,surfaceIllumination,createThermalColumn,centrifugalAcceleration,coriolisAcceleration,
    massFromDensity,surfaceGravity,PlanetarySimulation,environmentEnvelope} from '../src/index.mjs';

const config=JSON.parse(readFileSync(new URL('./four-planets.json',import.meta.url)));
function simulate(planet){
    const boundary=config.experimentalBoundary,rotation=createRigidRotation({periodS:planet.rotationPeriodS,axisInertial:boundary.axisInertial,phaseAtEpochRad:boundary.phaseAtEpochRad});
    const thermal=createThermalColumn(boundary.thermal),published=[];
    const rotationState=timeS=>{const value=rotation.at(timeS);return {phaseRad:value.phaseRad,orientationWxyz:value.orientationWxyz,
        bodyAxesInertial:value.bodyAxesInertial,angularVelocityInertial:value.angularVelocityInertial}};
    const initialLight=surfaceIllumination({rotation,timeS:0,starDirectionInertial:boundary.starDirectionInertial,incidentFluxWm2:boundary.incidentFluxWm2,latitudeRad:0,longitudeRad:0});
    const modules=[
        {id:'rotation',intervalS:60,priority:0,owns:['rotation'],update:({timeS,state})=>state.write('rotation',rotationState(timeS))},
        {id:'illumination',intervalS:300,priority:1,requires:['rotation'],owns:['illumination'],update:({timeS,state})=>state.write('illumination',surfaceIllumination({rotation,timeS,starDirectionInertial:boundary.starDirectionInertial,incidentFluxWm2:boundary.incidentFluxWm2,latitudeRad:0,longitudeRad:0}))},
        {id:'thermal',intervalS:600,priority:2,requires:['illumination'],owns:['thermal'],update:({timeS,stepS,state})=>{
            const previous=state.read('thermal'),light=state.read('illumination');
            state.write('thermal',thermal.step(previous,timeS-stepS,stepS,()=>({absorbedShortwave:light.localIncidentFluxWm2*(1-boundary.bondAlbedo)})).state);
        }},
        {id:'publish',intervalS:planet.rotationPeriodS/24,priority:3,requires:['rotation','illumination','thermal'],produces:['protocol'],update:({timeS,state})=>{
            const rot=rotation.at(timeS),position=[planet.radiusM,0,0],omegaBody=[0,0,rotation.angularSpeedRadS];
            published.push(environmentEnvelope({configurationId:'four-planet-rotation-demo',bodyId:planet.id,time:{epochId:'experimental-zero',scale:'MODEL',elapsedS:timeS},
                rotation:{periodS:planet.rotationPeriodS,phaseRad:rot.phaseRad,orientationWxyz:rot.orientationWxyz,angularVelocityInertial:rot.angularVelocityInertial},
                illumination:state.read('illumination'),thermal:state.read('thermal'),atmosphere:{massKg:planet.atmosphereMassKg,compositionMoleFraction:planet.compositionMoleFraction},
                dynamics:{centrifugalAccelerationMS2:centrifugalAcceleration(omegaBody,position),coriolisExampleMS2:coriolisAcceleration(omegaBody,[10,0,0])},
                provenance:{kind:'EXPERIMENTAL_DEMO',canonicalFields:config.dataStatus.canonicalFromRepository,provisionalFields:config.dataStatus.undefinedCanonical}}));
        }}
    ];
    const sim=new PlanetarySimulation({initialState:{rotation:rotationState(0),illumination:initialLight,thermal:{surfaceK:260,airK:230}},modules});
    sim.advance(planet.rotationPeriodS);
    const mass=massFromDensity(planet.radiusM,planet.bulkDensityKgM3);
    return {id:planet.id,name:planet.name,canonical:{...planet,massKg:mass,nonrotatingSurfaceGravityMS2:surfaceGravity(mass,planet.radiusM)},samples:published,
        diagnostics:{moduleUpdates:sim.diagnostics.length}};
}
const output={schemaVersion:'0.2',warning:config.dataStatus.warning,boundary:config.experimentalBoundary,planets:config.planets.map(simulate)};
if(process.argv.includes('--write'))writeFileSync(new URL('../validation/four-planet-demo.json',import.meta.url),JSON.stringify(output,null,2)+'\n');
console.log(JSON.stringify({schemaVersion:output.schemaVersion,planets:output.planets.map(p=>({id:p.id,name:p.name,samples:p.samples.length,diagnostics:p.diagnostics}))},null,2));
