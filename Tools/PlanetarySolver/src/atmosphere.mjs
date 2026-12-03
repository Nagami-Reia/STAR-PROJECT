import {GAS_CONSTANT,bounded,finite,positive} from './units.mjs';

export function meanMolarMass(components) {
    let fraction=0,mass=0;
    for(const gas of components){
        fraction+=bounded(gas.moleFraction,0,1,'mole fraction');
        mass+=gas.moleFraction*positive(gas.molarMassKgMol,'molar mass');
    }
    if(Math.abs(fraction-1)>1e-8) throw new RangeError('mole fractions must sum to one');
    return mass;
}
export const specificGasConstant = molarMassKgMol => GAS_CONSTANT/positive(molarMassKgMol,'molar mass');
export function referencePressure(atmosphereKg,radiusM,gravityMS2) {
    return bounded(atmosphereKg,0,Number.MAX_VALUE,'atmosphere mass')*
        positive(gravityMS2,'gravity')/(4*Math.PI*positive(radiusM,'radius')**2);
}

// Each interval uses constant g, a well-mixed ideal gas and a linear temperature profile.
// Altitude is geopotential for standard-atmosphere comparisons.
export function hydrostaticLayer({basePressurePa,baseTemperatureK,lapseKPerM,gravityMS2,gasConstant,deltaAltitudeM}) {
    const temperature=positive(baseTemperatureK,'base temperature');
    const r=positive(gasConstant,'specific gas constant'),g=positive(gravityMS2,'gravity');
    const lapse=finite(lapseKPerM,'lapse rate'),dz=finite(deltaAltitudeM,'altitude above layer base');
    const ratio=lapse*dz/temperature;
    if(ratio<=-1) throw new RangeError('layer temperature must remain positive');
    const integral=Math.abs(ratio)<1e-9 ? dz/temperature*(1-ratio/2) : Math.log1p(ratio)/lapse;
    const t=temperature*(1+ratio);
    const p=bounded(basePressurePa,0,Number.MAX_VALUE,'base pressure')*Math.exp(-g/r*integral);
    return {temperatureK:t,pressurePa:p,densityKgM3:p/(r*t),scaleHeightM:r*t/g};
}
