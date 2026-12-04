import {add,cross,scale,sub,vector} from './units.mjs';

export const surfaceVelocity=(omegaInertialRadS,positionFromCentreM)=>cross(vector(omegaInertialRadS,'angular velocity'),vector(positionFromCentreM,'position'));
export const coriolisAcceleration=(omegaFrameRadS,relativeVelocityMS)=>scale(cross(vector(omegaFrameRadS,'angular velocity'),vector(relativeVelocityMS,'relative velocity')),-2);
export const centrifugalAcceleration=(omegaFrameRadS,positionFromAxisM)=>scale(cross(vector(omegaFrameRadS,'angular velocity'),cross(vector(omegaFrameRadS,'angular velocity'),vector(positionFromAxisM,'position'))),-1);
export const effectiveGravity=(gravityAccelerationMS2,omegaFrameRadS,positionFromAxisM)=>add(vector(gravityAccelerationMS2,'gravity'),centrifugalAcceleration(omegaFrameRadS,positionFromAxisM));
