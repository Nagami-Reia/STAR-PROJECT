import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {resolve} from 'node:path';
import {createPressurePulse,samplePressurePulse} from '../src/pressure-pulse.mjs';

if(!process.argv[2])throw new Error('Provide the compiled pressure-pulse-native executable');
const native=JSON.parse(execFileSync(resolve(process.argv[2]),{encoding:'utf8'}));
const pulse=createPressurePulse({originM:[0,0,0],startS:1,reachM:10,speedMS:8,peakImpulseNS:180});
const near=samplePressurePulse(pulse,{fromS:0,toS:3,previousPointM:[4,0,0],pointM:[4,0,0],
    previousCentreM:[4,-1,0],centreM:[4,-1,0]});
const far=samplePressurePulse(pulse,{fromS:0,toS:3,previousPointM:[8,0,0],pointM:[8,0,0]});
const moving=samplePressurePulse(pulse,{fromS:1,toS:2.25,previousPointM:[-16,3,0],pointM:[16,3,0]});
const reference={nearS:near.elapsedS,farS:far.elapsedS,nearNS:near.impulseNS[0],farNS:far.impulseNS[0],
    nearTorqueNMS:near.angularImpulseNMS[2],movingS:moving.elapsedS};
let maxAbsDifference=0;
for(const [field,expected] of Object.entries(reference)) {
    const error=Math.abs(expected-native[field]);
    assert.ok(error<=1e-10,`${field}: ${error}`);
    maxAbsDifference=Math.max(maxAbsDifference,error);
}
console.log(JSON.stringify({reference,maxAbsDifference},null,2));
