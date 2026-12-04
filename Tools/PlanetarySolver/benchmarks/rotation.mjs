import {performance} from 'node:perf_hooks';
import {createRigidRotation,surfaceIllumination} from '../src/index.mjs';
const rotation=createRigidRotation({periodS:104400,axisInertial:[.1,.2,.974679434]});
const iterations=200000,start=performance.now();let checksum=0;
for(let i=0;i<iterations;i++)checksum+=surfaceIllumination({rotation,timeS:i*17,starDirectionInertial:[1,0,0],incidentFluxWm2:900,latitudeRad:.4,longitudeRad:-1.2}).localIncidentFluxWm2;
const elapsedMS=performance.now()-start;
console.log(JSON.stringify({node:process.version,iterations,elapsedMS,operationsPerSecond:iterations/(elapsedMS/1000),checksum},null,2));
