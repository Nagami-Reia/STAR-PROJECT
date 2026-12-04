import {positive} from '../units.mjs';
export class ModuleRegistry {
    #modules=[];
    register(module) {
        if(!module||typeof module.id!=='string'||!module.id||typeof module.update!=='function')throw new TypeError('module contract');
        if(this.#modules.some(x=>x.id===module.id))throw new Error('duplicate module '+module.id);
        positive(module.intervalS,'module interval');
        for(const key of ['requires','produces','owns']) if(!Array.isArray(module[key]??[]))throw new TypeError(module.id+' '+key);
        const owned=new Set(this.#modules.flatMap(x=>x.owns??[]));
        for(const value of module.owns??[]) if(owned.has(value))throw new Error('duplicate state owner '+value);
        this.#modules.push(Object.freeze({...module,requires:[...(module.requires??[])],produces:[...(module.produces??[])],owns:[...(module.owns??[])],priority:module.priority??0}));
        return this;
    }
    ordered(){return [...this.#modules].sort((a,b)=>a.priority-b.priority||a.id.localeCompare(b.id))}
    contracts(){return this.ordered().map(({update,serialize,restore,...contract})=>structuredClone(contract))}
    validate(initialNamespaces=[]) {
        const providers=new Map(),initial=new Set(initialNamespaces);
        for(const module of this.#modules) for(const field of [...module.owns,...module.produces]) {
            if(!providers.has(field))providers.set(field,module.id);
        }
        const edges=new Map(this.#modules.map(module=>[module.id,new Set()]));
        for(const module of this.#modules) for(const field of module.requires) {
            const provider=providers.get(field);
            if(!provider&&!initial.has(field))throw new Error(`missing input ${field} for ${module.id}`);
            if(provider&&provider!==module.id)edges.get(provider).add(module.id);
        }
        const visiting=new Set(),visited=new Set();
        const walk=id=>{if(visiting.has(id))throw new Error('module dependency cycle');if(visited.has(id))return;
            visiting.add(id);for(const next of edges.get(id))walk(next);visiting.delete(id);visited.add(id)};
        for(const id of edges.keys())walk(id);
        return this;
    }
}
