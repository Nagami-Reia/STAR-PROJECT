import {TAU,bounded,dot,finite,positive,scale} from './units.mjs';
import {clampUnit,orthonormalEastNorthUp,unit} from './math3d.mjs';

function wrapPi(value){let x=(value+Math.PI)%TAU;if(x<0)x+=TAU;return x-Math.PI}
export function dailyMeanFlux(incidentFluxWm2,latitudeRad,declinationRad) {
    bounded(incidentFluxWm2,0,Number.MAX_VALUE,'incident flux');
    if(!Number.isFinite(latitudeRad)||Math.abs(latitudeRad)>Math.PI/2) throw new RangeError('latitude');
    if(!Number.isFinite(declinationRad)||Math.abs(declinationRad)>Math.PI/2) throw new RangeError('declination');
    const x=-Math.tan(latitudeRad)*Math.tan(declinationRad);
    const sunset=x<=-1?Math.PI:x>=1?0:Math.acos(x);
    return incidentFluxWm2/Math.PI*(sunset*Math.sin(latitudeRad)*Math.sin(declinationRad)+
        Math.cos(latitudeRad)*Math.cos(declinationRad)*Math.sin(sunset));
}

export function surfaceIllumination({rotation,timeS,starDirectionInertial,incidentFluxWm2,latitudeRad,longitudeRad}) {
    if(!rotation?.at) throw new TypeError('rotation model');
    bounded(incidentFluxWm2,0,Number.MAX_VALUE,'incident flux');finite(timeS,'time');
    const starBody=unit(rotation.at(timeS).inertialToBody(starDirectionInertial),'star direction');
    const {east,north,up}=orthonormalEastNorthUp(latitudeRad,longitudeRad),cosZenith=clampUnit(dot(up,starBody));
    const zenith=Math.acos(cosZenith),elevation=Math.PI/2-zenith;
    const azimuth=Math.atan2(dot(starBody,east),dot(starBody,north));
    const substellarLatitude=Math.asin(clampUnit(starBody[2]));
    const substellarLongitude=Math.atan2(starBody[1],starBody[0]);
    const hourAngle=wrapPi(longitudeRad-substellarLongitude);
    const localSolarTimeHours=((12+hourAngle*12/Math.PI)%24+24)%24;
    const mean=dailyMeanFlux(incidentFluxWm2,latitudeRad,substellarLatitude);
    return {starDirectionBody:starBody,cosZenith,solarZenithRad:zenith,stellarElevationRad:elevation,
        stellarAzimuthRad:azimuth,isDay:cosZenith>0,localIncidentFluxWm2:incidentFluxWm2*Math.max(0,cosZenith),
        localSolarTimeHours,substellar:{latitudeRad:substellarLatitude,longitudeRad:substellarLongitude},
        terminatorNormalBody:starBody,dailyMeanFluxWm2:mean,dailyEnergyJm2:mean*rotation.periodS};
}

export function interceptedPowerNumerical({radiusM,incidentFluxWm2,starDirection=[1,0,0],samples=20000}) {
    positive(radiusM,'radius');bounded(incidentFluxWm2,0,Number.MAX_VALUE,'incident flux');
    if(!Number.isSafeInteger(samples)||samples<100) throw new RangeError('samples');
    const star=unit(starDirection),golden=Math.PI*(3-Math.sqrt(5));let sum=0;
    for(let i=0;i<samples;i++){
        const z=1-2*(i+.5)/samples,r=Math.sqrt(1-z*z),phi=i*golden;
        sum+=Math.max(0,dot([r*Math.cos(phi),r*Math.sin(phi),z],star));
    }
    return 4*Math.PI*radiusM**2*incidentFluxWm2*sum/samples;
}
