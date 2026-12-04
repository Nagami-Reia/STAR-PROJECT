import {finite} from '../units.mjs';
import {SimulationClock} from './clock.mjs';
import {ModuleRegistry} from './registry.mjs';
import {DeterministicScheduler} from './scheduler.mjs';
import {StateStore} from './state.mjs';

export class PlanetarySimulation {
    static snapshotVersion='0.2';
    constructor({initialState={},clock={},modules=[]}={}){
        this.state=new StateStore(initialState);this.clock=new SimulationClock(clock);this.registry=new ModuleRegistry();
        for(const module of modules)this.registry.register(module);
        this.registry.validate(Object.keys(initialState));
        this.modules=this.registry.ordered();this.scheduler=new DeterministicScheduler(this.modules,this.clock.elapsedS);this.diagnostics=[];
    }
    advance(deltaS){finite(deltaS,'time delta');if(deltaS<0)throw new RangeError('simulation advance must be nonnegative');
        const fromS=this.clock.elapsedS,toS=fromS+deltaS;this.scheduler.advance({fromS,toS,state:this.state,diagnostics:this.diagnostics});this.clock.elapsedS=toS;return this.state.read()}
    snapshot(){return {schemaVersion:PlanetarySimulation.snapshotVersion,clock:this.clock.snapshot(),state:this.state.snapshot(),scheduler:this.scheduler.snapshot(),
        modules:Object.fromEntries(this.modules.filter(m=>m.serialize).map(m=>[m.id,m.serialize()]))}}
    restore(snapshot){if(snapshot?.schemaVersion!==PlanetarySimulation.snapshotVersion)throw new RangeError('unsupported snapshot version');
        this.clock.restore(snapshot.clock);this.state.restore(snapshot.state);this.scheduler.restore(snapshot.scheduler);
        for(const module of this.modules)if(module.restore&&Object.hasOwn(snapshot.modules??{},module.id))module.restore(snapshot.modules[module.id]);return this}
}
