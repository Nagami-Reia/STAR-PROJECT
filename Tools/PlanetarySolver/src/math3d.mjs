import {cross,dot,norm,scale,vector} from './units.mjs';

export function unit(value,label='vector') {
    const v=vector(value,label),length=norm(v);
    if(length===0) throw new RangeError(label+' must be nonzero');
    return scale(v,1/length);
}
export const clampUnit=value=>Math.max(-1,Math.min(1,value));

// Public quaternion convention is [w,x,y,z], active rotation, body -> parent.
export function quaternion(value,label='quaternion') {
    if(!Array.isArray(value)||value.length!==4||!value.every(Number.isFinite)) throw new TypeError(label);
    const length=Math.hypot(...value);
    if(length===0) throw new RangeError(label+' must be nonzero');
    return value.map(x=>x/length);
}
export const quaternionConjugate=q=>{const [w,x,y,z]=quaternion(q);return [w,-x,-y,-z]};
export function quaternionMultiply(a,b) {
    const [aw,ax,ay,az]=quaternion(a),[bw,bx,by,bz]=quaternion(b);
    return quaternion([
        aw*bw-ax*bx-ay*by-az*bz,
        aw*bx+ax*bw+ay*bz-az*by,
        aw*by-ax*bz+ay*bw+az*bx,
        aw*bz+ax*by-ay*bx+az*bw
    ]);
}
export function quaternionFromAxisAngle(axis,angleRad) {
    if(!Number.isFinite(angleRad)) throw new RangeError('angle');
    const n=unit(axis,'rotation axis'),s=Math.sin(angleRad/2);
    return quaternion([Math.cos(angleRad/2),...n.map(x=>x*s)]);
}
export function quaternionRotate(q,value) {
    const [w,x,y,z]=quaternion(q),v=vector(value,'rotated vector');
    const qv=[x,y,z],t=scale(cross(qv,v),2);
    return v.map((component,i)=>component+w*t[i]+cross(qv,t)[i]);
}
export function quaternionMatrix(q) {
    return [[1,0,0],[0,1,0],[0,0,1]].map(axis=>quaternionRotate(q,axis));
}
export function orthonormalEastNorthUp(latitudeRad,longitudeRad) {
    if(!Number.isFinite(latitudeRad)||Math.abs(latitudeRad)>Math.PI/2) throw new RangeError('latitude');
    if(!Number.isFinite(longitudeRad)) throw new RangeError('longitude');
    const c=Math.cos(latitudeRad),s=Math.sin(latitudeRad),cl=Math.cos(longitudeRad),sl=Math.sin(longitudeRad);
    const up=[c*cl,c*sl,s],east=[-sl,cl,0],north=cross(up,east);
    return {east,north,up};
}
export const angleBetween=(a,b)=>Math.acos(clampUnit(dot(unit(a),unit(b))));
