import {G,TAU,add,cross,dot,norm,scale,sub,finite,positive,vector} from './units.mjs';
import {rotatingFrame} from './frames.mjs';

// Spherical monopole outside. Within the radius, only the explicitly selected
// uniform-density idealization has a defined gravity (shell theorem).
export function sphericalGravity(positionM,{massKg,radiusM,interior='undefined'}){
    const location=vector(positionM,'body-centred position');
    const mu=G*positive(massKg,'mass');
    const radius=positive(radiusM,'radius');
    if(!['undefined','uniform-density'].includes(interior))throw new RangeError('interior gravity model');
    const r=norm(location);
    if(r<radius&&interior==='undefined')return null;
    if(r===0)return [0,0,0];
    return scale(location,-mu/(r<radius?radius**3:r**3));
}

// Pole and meridian hint are defined in inertial axes. The hint is projected
// onto the equator. Positive spin obeys the right-hand rule about the pole.
export function bodyFrameAt(centre,spin,elapsedS){
    const pole=vector(spin.pole,'spin pole');
    const z=scale(pole,1/positive(norm(pole),'spin pole length'));
    const hint=vector(spin.meridianDirection,'meridian direction');
    const projected=sub(hint,scale(z,dot(hint,z)));
    if(norm(projected)<=1e-12*norm(hint))throw new RangeError('meridian direction parallel to pole');
    const x0=scale(projected,1/norm(projected)),y0=cross(z,x0);
    const rate=finite(spin.rateRadS,'spin rate');
    const dt=finite(elapsedS,'elapsed time')-finite(spin.epochS,'spin epoch');
    const angle=(finite(spin.phaseRad,'spin phase')%TAU)+(rate===0?0:rate*(dt%(TAU/Math.abs(rate))));
    const c=Math.cos(angle),s=Math.sin(angle);
    const axes=[add(scale(x0,c),scale(y0,s)),add(scale(x0,-s),scale(y0,c)),z];
    const omegaRadS=scale(z,rate);
    return {axes,omegaRadS,frame:rotatingFrame({originM:centre.p,originVelocityMS:centre.v,axes,omegaRadS})};
}

// Body-relative sample. External tidal fields and translation of the frame
// are outside this model; common acceleration at the body centre cancels.
export function sampleBodyEnvironment({provider,dataset,bodyId,elapsedS,body,spin,localPositionM,localVelocityMS=[0,0,0]}){
    const centre=provider.state(dataset,bodyId,elapsedS);
    if(centre==null||spin==null)return null;
    const orientation=bodyFrameAt(centre,spin,elapsedS);
    const p=vector(localPositionM,'local position'),v=vector(localVelocityMS,'local velocity');
    const gravityMS2=sphericalGravity(p,body);
    if(gravityMS2==null)return null;
    const omegaLocal=[0,0,spin.rateRadS];
    const centrifugalMS2=scale(cross(omegaLocal,cross(omegaLocal,p)),-1);
    const coriolisMS2=scale(cross(omegaLocal,v),-2);
    const staticEffectiveGravityMS2=add(gravityMS2,centrifugalMS2);
    const staticMagnitude=norm(staticEffectiveGravityMS2);
    return {
        centrePositionM:centre.p,centreVelocityMS:centre.v,
        rotationAxes:orientation.axes,spinInertialRadS:orientation.omegaRadS,
        inertialState:orientation.frame.toInertial({p,v}),
        gravityMS2,centrifugalMS2,coriolisMS2,staticEffectiveGravityMS2,
        bodyFixedFreeFallMS2:add(staticEffectiveGravityMS2,coriolisMS2),
        up:staticMagnitude===0?null:scale(staticEffectiveGravityMS2,-1/staticMagnitude)
    };
}
