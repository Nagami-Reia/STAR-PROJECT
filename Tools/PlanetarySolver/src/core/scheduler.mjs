import {finite} from '../units.mjs';
import {StateStore} from './state.mjs';
import {ModuleRegistry} from './registry.mjs';

function sampleTime({originS,index},intervalS) {
    if(!Number.isSafeInteger(index)||index<0)throw new RangeError('module sample index');
    return finite(originS+index*intervalS,'module sample time');
}

function nextTime(grid,intervalS,previousS) {
    const next=sampleTime(grid,intervalS);
    if(next<=previousS)throw new RangeError('module interval cannot advance at this epoch');
    return next;
}

export class DeterministicScheduler {
    #modules;
    #next;
    #grid;
    constructor(modules,startS=0) {
        finite(startS,'start time');
        const registry=new ModuleRegistry();
        for(const module of modules)registry.register(module);
        this.#modules=registry.ordered();
        this.#grid=new Map(this.#modules.map(({id})=>[id,{originS:startS,index:1}]));
        this.#next=new Map(this.#modules.map(({id,intervalS})=>[id,nextTime(this.#grid.get(id),intervalS,startS)]));
    }
    advance({fromS,toS,state,diagnostics=[]}){
        finite(fromS,'from time');
        finite(toS,'to time');
        if(toS<fromS)throw new RangeError('scheduler only advances forward');
        const tolerance=Math.min(Number.EPSILON*4*Math.max(Math.abs(fromS),Math.abs(toS)),
            Math.min(...this.#modules.map(module=>module.intervalS))/4);
        if(![...this.#next.values()].some(due=>due-toS<=tolerance))return;
        const pending=new StateStore(state.snapshot());
        const next=new Map(this.#next);
        const grid=new Map(this.#grid);
        const records=[];
        const checkpoints=new Map();
        try {
            while(true) {
                const due=Math.min(...next.values());
                if(due-toS>tolerance)break;
                if(due<fromS-tolerance)throw new RangeError('schedule precedes simulation clock');
                const batch=this.#modules.filter(module=>
                    next.get(module.id)-due<=tolerance&&next.get(module.id)-toS<=tolerance);
                const timeS=due;
                for(const module of batch) {
                    for(const field of module.requires)
                        if(!pending.has(field))throw new Error(`input ${field} is not available at ${timeS} for ${module.id}`);
                    if(module.serialize&&module.restore&&!checkpoints.has(module))
                        checkpoints.set(module,structuredClone(module.serialize()));
                    const started=performance.now();
                    const result=module.update({timeS,stepS:module.intervalS,state:pending});
                    if(typeof result?.then==='function') {
                        Promise.resolve(result).catch(()=>{});
                        throw new TypeError('module update must be synchronous: '+module.id);
                    }
                    records.push({moduleId:module.id,timeS,durationMS:performance.now()-started});
                    const cadence=grid.get(module.id);
                    const nextSample={originS:cadence.originS,index:cadence.index+1};
                    next.set(module.id,nextTime(nextSample,module.intervalS,next.get(module.id)));
                    grid.set(module.id,nextSample);
                }
            }
        } catch(error) {
            const failures=[error];
            for(const [module,snapshot] of [...checkpoints].reverse()) {
                try {module.restore(snapshot);}
                catch(rollbackError) {failures.push(rollbackError);}
            }
            if(failures.length>1)throw new AggregateError(failures,'simulation module rollback failed');
            throw error;
        }
        state.restore(pending.snapshot());
        this.#next=next;
        this.#grid=grid;
        for(const record of records)diagnostics.push(record);
    }
    snapshot(){return Object.fromEntries([...this.#next].sort())}
    gridSnapshot(){return structuredClone(Object.fromEntries([...this.#grid].sort()))}
    restore(value,elapsedS=-Infinity,cadences) {
        if(!value||typeof value!=='object'||Array.isArray(value)||Object.keys(value).length!==this.#modules.length)
            throw new TypeError('scheduler snapshot');
        const next=new Map();
        const grid=new Map();
        if(cadences!=null&&(typeof cadences!=='object'||Array.isArray(cadences)||
            Object.keys(cadences).length!==this.#modules.length))throw new TypeError('scheduler grid snapshot');
        for(const module of this.#modules) {
            const due=value[module.id];
            if(!Object.hasOwn(value,module.id)||!Number.isFinite(due)||due<elapsedS)
                throw new TypeError('scheduler snapshot');
            next.set(module.id,due);
            const cadence=cadences==null?{originS:due,index:0}:cadences[module.id];
            if(!cadence||!Number.isFinite(cadence.originS)||sampleTime(cadence,module.intervalS)!==due)
                throw new TypeError('scheduler grid snapshot');
            grid.set(module.id,{...cadence});
        }
        this.#next=next;
        this.#grid=grid;
    }
}
