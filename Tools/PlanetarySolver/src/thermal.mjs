import {bounded,finite,positive} from './units.mjs';
import {blackbodyFlux,grayEmissivity,opticalDepth} from './radiation.mjs';

// Transparent shortwave except for an explicit atmospheric absorbed fraction.
// Both layers emit thermally. Exchanges cancel from the top-of-atmosphere budget.
export function createThermalColumn({surfaceCapacity,airCapacity,columnKgM2,absorptionM2Kg,heatExchange,airShortwaveFraction=0}){
    positive(surfaceCapacity,'surface heat capacity');positive(airCapacity,'air heat capacity');
    bounded(heatExchange,0,Number.MAX_VALUE,'heat exchange');
    bounded(airShortwaveFraction,0,1,'atmosphere shortwave fraction');
    const emissivity=grayEmissivity(opticalDepth(columnKgM2,absorptionM2Kg));
    function budget(state,forcing){
        const {surfaceK,airK}=state;
        positive(surfaceK,'surface temperature');positive(airK,'air temperature');
        const absorbed=bounded(forcing.absorbedShortwave,0,Number.MAX_VALUE,'absorbed shortwave');
        const internal=bounded(forcing.internalFlux??0,0,Number.MAX_VALUE,'internal heat');
        const surface=blackbodyFlux(surfaceK),air=emissivity*blackbodyFlux(airK);
        const transfer=heatExchange*(surfaceK-airK);
        const surfaceNet=absorbed*(1-airShortwaveFraction)+internal+air-surface-transfer;
        const airNet=absorbed*airShortwaveFraction+emissivity*surface-2*air+transfer;
        return {surfaceNet,airNet,outgoingLongwave:(1-emissivity)*surface+air,
            netColumn:surfaceNet+airNet,emissivity};
    }
    const offset=(s,b,dt)=>({surfaceK:s.surfaceK+dt*b.surfaceNet/surfaceCapacity,airK:s.airK+dt*b.airNet/airCapacity});
    function step(state,timeS,dtS,forcingAt){
        finite(timeS,'time');positive(dtS,'time step');
        const a=budget(state,forcingAt(timeS));
        const b=budget(offset(state,a,dtS/2),forcingAt(timeS+dtS/2));
        const c=budget(offset(state,b,dtS/2),forcingAt(timeS+dtS/2));
        const d=budget(offset(state,c,dtS),forcingAt(timeS+dtS));
        const average=field=>(a[field]+2*b[field]+2*c[field]+d[field])/6;
        const next=offset(state,{surfaceNet:average('surfaceNet'),airNet:average('airNet')},dtS);
        positive(next.surfaceK,'unstable surface temperature');positive(next.airK,'unstable atmospheric temperature');
        const energyChange=surfaceCapacity*(next.surfaceK-state.surfaceK)+airCapacity*(next.airK-state.airK);
        return {state:next,energyChangeJm2:energyChange,
            integratedNetJm2:dtS*average('netColumn'),budget:budget(next,forcingAt(timeS+dtS))};
    }
    return {budget,step,emissivity};
}
