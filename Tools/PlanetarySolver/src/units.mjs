export const G = 6.67430e-11;
export const SIGMA = 5.670374419e-8;
export const GAS_CONSTANT = 8.31446261815324;
export const AU = 149597870700;
export const DAY = 86400;
export const TAU = 2 * Math.PI;

export function finite(value, label) {
    if (!Number.isFinite(value)) throw new RangeError(label);
    return value;
}
export function positive(value, label) {
    if (finite(value, label) <= 0) throw new RangeError(label);
    return value;
}
export function bounded(value, min, max, label) {
    if (finite(value, label) < min || value > max) throw new RangeError(label);
    return value;
}
export function vector(value, label) {
    if (!Array.isArray(value) || value.length !== 3 || ![value[0],value[1],value[2]].every(Number.isFinite))
        throw new TypeError(label);
    return value;
}
export const add = (a,b) => a.map((v,i)=>v+b[i]);
export const sub = (a,b) => a.map((v,i)=>v-b[i]);
export const scale = (a,k) => a.map(v=>v*k);
export const dot = (a,b) => a.reduce((sum,v,i)=>sum+v*b[i],0);
export const cross = (a,b) => a.map((_,i)=>a[(i+1)%3]*b[(i+2)%3]-a[(i+2)%3]*b[(i+1)%3]);
export const norm = a => Math.hypot(...a);
export const metresFromAu = au => finite(au,'AU') * AU;
export const centimetresFromMetres = m => finite(m,'metres') * 100;
export const metresFromCentimetres = cm => finite(cm,'centimetres') / 100;
