import {bounded,positive,SIGMA} from './units.mjs';

export function incidentFlux(watts, distanceM) {
    return positive(watts,'luminosity')/(4*Math.PI*positive(distanceM,'distance')**2);
}
export function orbitMeanFlux(watts, semiMajorM, eccentricity) {
    const e=bounded(eccentricity,0,1,'eccentricity');
    if(e===1) throw new RangeError('elliptic orbit required');
    return incidentFlux(watts,semiMajorM)/Math.sqrt(1-e*e);
}
export function radiativeBudget(watts, distanceM, bondAlbedo) {
    const flux=incidentFlux(watts,distanceM);
    const absorbedGlobalMean=flux*(1-bounded(bondAlbedo,0,1,'Bond albedo'))/4;
    return {incidentFlux:flux,absorbedGlobalMean,equilibriumTemperatureK:(absorbedGlobalMean/SIGMA)**0.25};
}

// Plane-parallel, homogeneous, non-scattering, LTE slab along one specified ray.
export function transferRay(incoming, sourceRadiance, opticalDepth, directionCosine) {
    bounded(incoming,0,Number.MAX_VALUE,'incoming radiance');
    bounded(sourceRadiance,0,Number.MAX_VALUE,'source radiance');
    bounded(opticalDepth,0,Number.MAX_VALUE,'optical depth');
    bounded(directionCosine,0,1,'direction cosine');
    const pathDepth=opticalDepth===0 ? 0 : opticalDepth/directionCosine;
    return incoming*Math.exp(-pathDepth)-sourceRadiance*Math.expm1(-pathDepth);
}

// Band-effective mass absorption times column mass. Coefficients are model inputs.
export function opticalDepth(columnKgM2, absorptionM2Kg) {
    return bounded(columnKgM2,0,Number.MAX_VALUE,'column mass')*
        bounded(absorptionM2Kg,0,Number.MAX_VALUE,'specific absorption');
}
export const blackbodyFlux = temperatureK => SIGMA*bounded(temperatureK,0,Number.MAX_VALUE,'temperature')**4;
export const grayEmissivity = tau => -Math.expm1(-bounded(tau,0,Number.MAX_VALUE,'optical depth'));
