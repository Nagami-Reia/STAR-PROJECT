import {G,SIGMA,positive} from './units.mjs';

export function massFromDensity(radiusM, densityKgM3) {
    return 4*Math.PI/3 * positive(radiusM,'radius')**3 * positive(densityKgM3,'density');
}
export function surfaceGravity(massKg, radiusM) {
    return G*positive(massKg,'mass')/positive(radiusM,'radius')**2;
}
export function escapeSpeed(massKg, radiusM) {
    return Math.sqrt(2*surfaceGravity(massKg,radiusM)*radiusM);
}
export function luminosity(radiusM, effectiveTemperatureK) {
    return 4*Math.PI*positive(radiusM,'stellar radius')**2 * SIGMA *
        positive(effectiveTemperatureK,'effective temperature')**4;
}
