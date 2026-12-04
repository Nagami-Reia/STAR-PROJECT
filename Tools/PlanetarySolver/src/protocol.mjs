import {finite} from './units.mjs';
export const ENVIRONMENT_SCHEMA_VERSION='0.2';
export const SOLVER_VERSION='0.2.0';
export function environmentEnvelope({configurationId,bodyId,time,rotation,illumination,thermal=null,atmosphere=null,dynamics=null,provenance={kind:'SOLVER'}}){
    if(typeof configurationId!=='string'||!configurationId||typeof bodyId!=='string'||!bodyId)throw new TypeError('output identity');
    if(typeof time?.epochId!=='string'||!time.epochId||!['MODEL','TAI','TDB'].includes(time.scale))
        throw new TypeError('output time metadata');
    finite(time?.elapsedS,'output time');
    return {schemaVersion:ENVIRONMENT_SCHEMA_VERSION,solver:{version:SOLVER_VERSION,model:'rotation-environment',level:'L1'},configurationId,bodyId,
        time:structuredClone(time),units:'SI',frames:{orientation:'body-to-system-inertial',quaternionOrder:'wxyz',longitude:'east-positive'},
        rotation:structuredClone(rotation),illumination:structuredClone(illumination),thermal:structuredClone(thermal),atmosphere:structuredClone(atmosphere),
        dynamics:structuredClone(dynamics),provenance:structuredClone(provenance)};
}
