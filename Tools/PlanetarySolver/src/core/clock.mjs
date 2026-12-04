import {finite} from '../units.mjs';
export class SimulationClock {
    constructor({epochId='model-zero',scale='MODEL',elapsedS=0}={}) {
        if(typeof epochId!=='string'||!epochId)throw new TypeError('epoch ID');
        if(!['MODEL','TAI','TDB'].includes(scale))throw new RangeError('time scale');
        this.epochId=epochId;this.scale=scale;this.elapsedS=finite(elapsedS,'elapsed time');
    }
    advance(deltaS){this.elapsedS+=finite(deltaS,'time delta');return this.elapsedS}
    snapshot(){return {epochId:this.epochId,scale:this.scale,elapsedS:this.elapsedS}}
    restore(value){const next=new SimulationClock(value);Object.assign(this,next)}
}
