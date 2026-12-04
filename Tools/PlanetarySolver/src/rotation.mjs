import {TAU,add,cross,dot,finite,positive,scale,sub,vector} from './units.mjs';
import {orthonormalEastNorthUp,quaternion,quaternionConjugate,quaternionFromAxisAngle,quaternionMatrix,quaternionMultiply,quaternionRotate,unit} from './math3d.mjs';

function wrappedPhase(elapsedS,periodS,sense,phaseRad) {
    const cycles=(elapsedS%periodS)/periodS;
    let phase=(phaseRad+sense*TAU*cycles)%TAU;
    if(phase<0) phase+=TAU;
    return phase;
}

export function createRigidRotation({periodS,axisInertial=[0,0,1],epochS=0,phaseAtEpochRad=0,
    sense=1,initialOrientation=[1,0,0,0]}={}) {
    positive(periodS,'rotation period');finite(epochS,'rotation epoch');finite(phaseAtEpochRad,'rotation phase');
    if(sense!==1&&sense!==-1) throw new RangeError('rotation sense must be 1 or -1');
    const axis=unit(axisInertial,'rotation axis'),base=quaternion(initialOrientation),omega=sense*TAU/periodS;
    function phase(timeS) { return wrappedPhase(finite(timeS,'time')-epochS,periodS,sense,phaseAtEpochRad); }
    function orientation(timeS) { return quaternionMultiply(quaternionFromAxisAngle(axis,phase(timeS)),base); }
    function at(timeS) {
        const q=orientation(timeS),inverse=quaternionConjugate(q),axes=quaternionMatrix(q);
        return {phaseRad:phase(timeS),orientationWxyz:q,bodyAxesInertial:axes,
            angularVelocityInertial:scale(axis,omega),bodyToInertial:v=>quaternionRotate(q,v),
            inertialToBody:v=>quaternionRotate(inverse,v)};
    }
    function transformStateToInertial(state,timeS,{originM=[0,0,0],originVelocityMS=[0,0,0]}={}) {
        const frame=at(timeS),offset=frame.bodyToInertial(vector(state.positionM,'position'));
        return {positionM:add(originM,offset),velocityMS:add(originVelocityMS,
            add(frame.bodyToInertial(vector(state.velocityMS,'velocity')),cross(frame.angularVelocityInertial,offset)))};
    }
    function transformStateToBody(state,timeS,{originM=[0,0,0],originVelocityMS=[0,0,0]}={}) {
        const frame=at(timeS),offset=sub(vector(state.positionM,'position'),originM);
        return {positionM:frame.inertialToBody(offset),velocityMS:frame.inertialToBody(
            sub(sub(vector(state.velocityMS,'velocity'),originVelocityMS),cross(frame.angularVelocityInertial,offset)))};
    }
    function localFrame(latitudeRad,longitudeRad,timeS) {
        const body=orthonormalEastNorthUp(latitudeRad,longitudeRad),frame=at(timeS);
        return Object.fromEntries(Object.entries(body).map(([name,value])=>[name+'Inertial',frame.bodyToInertial(value)]));
    }
    return Object.freeze({periodS,axisInertial:axis,epochS,phaseAtEpochRad,sense,angularSpeedRadS:omega,
        phase,orientation,at,transformStateToInertial,transformStateToBody,localFrame});
}

export function createAxisAdapter({targetUnitsPerMetre,rows,name='target',handedness}={}) {
    positive(targetUnitsPerMetre,'target unit scale');
    if(!Array.isArray(rows)||rows.length!==3||rows.some(row=>!Array.isArray(row)||row.length!==3||!row.every(Number.isFinite)))
        throw new TypeError('axis adapter rows');
    for(let i=0;i<3;i++) for(let j=0;j<3;j++) {
        const expected=i===j?1:0,actual=dot(rows[i],rows[j]);
        if(Math.abs(actual-expected)>1e-12) throw new RangeError('axis adapter must be orthonormal');
    }
    if(!['left','right'].includes(handedness)) throw new RangeError('target handedness must be explicit');
    const direction=v=>rows.map(row=>dot(row,vector(v,'direction')));
    const inverseDirection=v=>rows[0].map((_,i)=>rows.reduce((sum,row,j)=>sum+row[i]*v[j],0));
    return Object.freeze({name,handedness,targetUnitsPerMetre,direction,inverseDirection,
        positionMetres:v=>scale(direction(v),targetUnitsPerMetre),metresFromPosition:v=>scale(inverseDirection(v),1/targetUnitsPerMetre)});
}
