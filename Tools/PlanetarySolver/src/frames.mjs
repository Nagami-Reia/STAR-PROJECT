import {add,sub,cross,dot,norm,scale,finite,vector,TAU} from './units.mjs';

// Row vectors of local axes in a right-handed parent inertial frame.
export function rotatingFrame({originM,originVelocityMS,axes,omegaRadS}) {
    vector(originM,'origin');vector(originVelocityMS,'origin velocity');vector(omegaRadS,'angular velocity');
    if(!Array.isArray(axes)||axes.length!==3) throw new TypeError('frame basis');
    for(const axis of axes) vector(axis,'frame axis');
    if(axes.some(axis=>Math.abs(norm(axis)-1)>1e-10)||
        Math.abs(dot(axes[0],axes[1]))>1e-10||
        norm(sub(cross(axes[0],axes[1]),axes[2]))>1e-10) throw new RangeError('right-handed orthonormal basis required');
    const rotate = v => axes.reduce((p,n,i)=>add(p,scale(n,v[i])),[0,0,0]);
    const inverse = v => axes.map(axis=>dot(axis,v));
    function toInertial(local) {
        const offset=rotate(vector(local.p,'position'));
        return {p:add(originM,offset),v:add(originVelocityMS,add(rotate(vector(local.v,'velocity')),cross(omegaRadS,offset)))};
    }
    function toLocal(inertial) {
        const offset=sub(vector(inertial.p,'position'),originM);
        return {p:inverse(offset),v:inverse(sub(sub(vector(inertial.v,'velocity'),originVelocityMS),cross(omegaRadS,offset)))};
    }
    return {toInertial,toLocal};
}
export function spinAboutZ({originM,originVelocityMS,rateRadS,angleAtEpochRad=0,elapsedS}) {
    finite(rateRadS,'spin rate');finite(elapsedS,'elapsed time');finite(angleAtEpochRad,'epoch orientation');
    const spin=rateRadS===0?0:rateRadS*(elapsedS%(TAU/Math.abs(rateRadS)));
    const angle=(angleAtEpochRad%TAU)+spin;
    const c=Math.cos(angle),s=Math.sin(angle);
    return rotatingFrame({originM,originVelocityMS,axes:[[c,s,0],[-s,c,0],[0,0,1]],omegaRadS:[0,0,rateRadS]});
}
