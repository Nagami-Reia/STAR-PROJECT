import {bounded,finite,positive} from './units.mjs';
import {createThermalColumn} from './thermal.mjs';

// Equal-area finite volumes in x=sin(latitude). Flux across the two polar faces is zero.
export function createZonalClimate({cellCount,transportWm2K,...parameters}){
    if(!Number.isInteger(cellCount)||cellCount<4||cellCount>2048)throw new RangeError('latitude cell count');
    bounded(transportWm2K,0,Number.MAX_VALUE,'meridional transport');
    const column=createThermalColumn(parameters);
    const dx=2/cellCount;
    const x=Array.from({length:cellCount},(_,i)=>-1+(i+.5)*dx);
    const coefficients=x.slice(1).map((_,i)=>transportWm2K*(1-(-1+(i+1)*dx)**2)/dx**2);
    const maxTransportStep=transportWm2K===0?Infinity:parameters.surfaceCapacity/
        Math.max(...x.map((_,i)=>(coefficients[i-1]??0)+(coefficients[i]??0)));
    const average=values=>values.reduce((sum,v)=>sum+v,0)/cellCount;
    function transportEuler(state,seconds){
        const power=Array(cellCount).fill(0);
        for(let i=0;i<coefficients.length;i++){
            const exchange=coefficients[i]*(state[i+1].surfaceK-state[i].surfaceK);
            power[i]+=exchange;
            power[i+1]-=exchange;
        }
        return state.map((cell,i)=>({...cell,surfaceK:cell.surfaceK+seconds*power[i]/parameters.surfaceCapacity}));
    }
    function redistribute(state,seconds){
        const twice=transportEuler(transportEuler(state,seconds),seconds);
        return state.map((cell,i)=>({...cell,surfaceK:(cell.surfaceK+twice[i].surfaceK)/2}));
    }
    function step(state,timeS,stepS,forcingAt){
        finite(timeS,'time');positive(stepS,'time step');
        if(!Array.isArray(state)||state.length!==cellCount)throw new RangeError('latitude state size');
        if(stepS/2>maxTransportStep)throw new RangeError('time step exceeds transport stability limit');
        for(const cell of state){positive(cell.surfaceK,'surface temperature');positive(cell.airK,'air temperature')}
        const first=redistribute(state,stepS/2);
        const middle=first.map((cell,i)=>column.step(cell,timeS,stepS,t=>forcingAt(x[i],t)));
        const final=redistribute(middle.map(r=>r.state),stepS/2);
        const energyChangeJm2=average(final.map((cell,i)=>parameters.surfaceCapacity*(cell.surfaceK-state[i].surfaceK)+
            parameters.airCapacity*(cell.airK-state[i].airK)));
        const forcingJm2=average(middle.map(r=>r.integratedNetJm2));
        return {state:final,energyChangeJm2,forcingJm2,residualJm2:energyChangeJm2-forcingJm2};
    }
    return {step,maxTransportStep,x:Object.freeze(x)};
}
