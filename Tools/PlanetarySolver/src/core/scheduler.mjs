import {finite} from '../units.mjs';
export class DeterministicScheduler {
    #modules;#next=new Map();
    constructor(modules,startS=0){this.#modules=[...modules];for(const m of modules)this.#next.set(m.id,finite(startS,'start time')+m.intervalS)}
    advance({fromS,toS,state,diagnostics=[]}){
        finite(fromS,'from time');finite(toS,'to time');if(toS<fromS)throw new RangeError('scheduler only advances forward');
        while(true){
            let due=Infinity;for(const value of this.#next.values())due=Math.min(due,value);
            if(due>toS+Number.EPSILON*Math.max(1,Math.abs(toS)))break;
            const batch=this.#modules.filter(m=>Math.abs(this.#next.get(m.id)-due)<=1e-12).sort((a,b)=>a.priority-b.priority||a.id.localeCompare(b.id));
            for(const module of batch){
                const started=performance.now();
                module.update({timeS:due,stepS:module.intervalS,state});
                diagnostics.push({moduleId:module.id,timeS:due,durationMS:performance.now()-started});
                this.#next.set(module.id,due+module.intervalS);
            }
        }
    }
    snapshot(){return Object.fromEntries([...this.#next].sort())}
    restore(value){for(const module of this.#modules){const next=value?.[module.id];if(!Number.isFinite(next))throw new TypeError('scheduler snapshot');this.#next.set(module.id,next)}}
}
