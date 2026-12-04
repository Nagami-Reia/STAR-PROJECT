import {finite} from '../units.mjs';
import {SimulationClock} from './clock.mjs';
import {ModuleRegistry} from './registry.mjs';
import {DeterministicScheduler} from './scheduler.mjs';
import {StateStore} from './state.mjs';

export class PlanetarySimulation {
    static snapshotVersion='0.2';
    #updating=false;
    constructor({initialState={},clock={},modules=[]}={}){
        this.state=new StateStore(initialState);this.clock=new SimulationClock(clock);this.registry=new ModuleRegistry();
        for(const module of modules)this.registry.register(module);
        this.registry.validate(Object.keys(initialState));
        this.modules=this.registry.ordered();this.scheduler=new DeterministicScheduler(this.modules,this.clock.elapsedS);this.diagnostics=[];
    }
    advance(deltaS) {
        finite(deltaS,'time delta');
        if(deltaS<0)throw new RangeError('simulation advance must be nonnegative');
        if(this.#updating)throw new Error('simulation is already updating');
        const fromS=this.clock.elapsedS,toS=fromS+deltaS;
        if(deltaS>0&&toS===fromS)throw new RangeError('time delta cannot advance at this epoch');
        this.#updating=true;
        try {
            this.scheduler.advance({fromS,toS,state:this.state,diagnostics:this.diagnostics});
            this.clock.elapsedS=toS;
            return this.state.read();
        } finally {this.#updating=false;}
    }
    snapshot(){return {schemaVersion:PlanetarySimulation.snapshotVersion,clock:this.clock.snapshot(),state:this.state.snapshot(),scheduler:this.scheduler.snapshot(),
        schedulerGrid:this.scheduler.gridSnapshot(),modules:Object.fromEntries(this.modules.filter(m=>m.serialize).map(m=>[m.id,m.serialize()]))}}
    restore(snapshot) {
        if(this.#updating)throw new Error('simulation is already updating');
        if(snapshot?.schemaVersion!==PlanetarySimulation.snapshotVersion)throw new RangeError('unsupported snapshot version');
        const {clock,state,scheduler,schedulerGrid,modules}=structuredClone(snapshot);
        if(!clock||!['epochId','scale','elapsedS'].every(key=>Object.hasOwn(clock,key)))
            throw new TypeError('clock snapshot');
        const proposedClock=new SimulationClock(clock);
        const proposedState=new StateStore();
        proposedState.restore(state);
        const proposedScheduler=new DeterministicScheduler(this.modules);
        proposedScheduler.restore(scheduler,proposedClock.elapsedS,schedulerGrid);
        this.#updating=true;
        const checkpoints=new Map();
        try {
            for(const module of this.modules) {
                if(!module.restore)continue;
                if(!Object.hasOwn(modules??{},module.id))throw new TypeError('missing module snapshot: '+module.id);
                checkpoints.set(module,structuredClone(module.serialize()));
                module.restore(modules[module.id]);
            }
            this.clock.restore(proposedClock.snapshot());
            this.state.restore(proposedState.snapshot());
            this.scheduler.restore(proposedScheduler.snapshot(),proposedClock.elapsedS,proposedScheduler.gridSnapshot());
            this.diagnostics.length=0;
            return this;
        } catch(error) {
            const failures=[error];
            for(const [module,value] of [...checkpoints].reverse()) {
                try {module.restore(value);}
                catch(rollbackError) {failures.push(rollbackError);}
            }
            if(failures.length>1)throw new AggregateError(failures,'simulation snapshot rollback failed');
            throw error;
        } finally {this.#updating=false;}
    }
}
