import {createRigidRotation} from './rotation.mjs';
import {surfaceIllumination} from './illumination.mjs';
import {environmentEnvelope} from './protocol.mjs';
import {bounded} from './units.mjs';

export function sampleRotationEnvironment({configurationId,bodyId,time,rotation,boundary,site,
    thermal=null,atmosphere=null,dynamics=null,provenance}) {
    const model=createRigidRotation(rotation);
    const state=model.at(time?.elapsedS);
    const {latitudeRad}=site;
    const longitudeRad=bounded(site.longitudeRad,-Math.PI,Math.PI,'longitude');
    const illumination=surfaceIllumination({rotation:model,timeS:time.elapsedS,
        starDirectionInertial:boundary.starDirectionInertial,incidentFluxWm2:boundary.incidentFluxWm2,
        latitudeRad,longitudeRad});
    return environmentEnvelope({configurationId,bodyId,time,
        rotation:{periodS:model.periodS,phaseRad:state.phaseRad,orientationWxyz:state.orientationWxyz,
            angularVelocityInertial:state.angularVelocityInertial},
        illumination:{...illumination,site:{latitudeRad,longitudeRad}},thermal,atmosphere,dynamics,provenance});
}
