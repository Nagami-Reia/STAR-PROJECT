import {finite,positive} from '../units.mjs';

const compareModules=(a,b)=>a.priority-b.priority||(a.id<b.id?-1:a.id>b.id?1:0);
const within=(field,parent)=>field===parent||field.startsWith(parent+'.');

export class ModuleRegistry {
    #modules=[];
    register(module) {
        if(!module||typeof module.id!=='string'||!module.id||typeof module.update!=='function')throw new TypeError('module contract');
        if(this.#modules.some(x=>x.id===module.id))throw new Error('duplicate module '+module.id);
        positive(module.intervalS,'module interval');
        for(const key of ['requires','produces','owns']) {
            const fields=module[key]??[];
            if(!Array.isArray(fields)||!fields.every(field=>typeof field==='string'&&field))throw new TypeError(module.id+' '+key);
        }
        if((module.serialize!==undefined||module.restore!==undefined)&&
            (typeof module.serialize!=='function'||typeof module.restore!=='function'))
            throw new TypeError('module must provide paired serialize and restore hooks: '+module.id);
        const claimed=new Set(this.#modules.flatMap(x=>[...x.owns,...x.produces]));
        for(const field of [...(module.owns??[]),...(module.produces??[])])
            if([...claimed].some(other=>within(field,other)||within(other,field)))
                throw new Error('duplicate state provider '+field);
        this.#modules.push(Object.freeze({...module,requires:Object.freeze([...(module.requires??[])]),
            produces:Object.freeze([...(module.produces??[])]),owns:Object.freeze([...(module.owns??[])]),
            priority:finite(module.priority??0,'module priority')}));
        return this;
    }
    ordered(){return this.#ordered()}
    contracts(){return this.ordered().map(({update,serialize,restore,...contract})=>structuredClone(contract))}
    validate(initialNamespaces=[]) {
        this.#ordered(new Set(initialNamespaces));
        return this;
    }

    #ordered(initial) {
        const providers=new Map(this.#modules.flatMap(module=>[...module.owns,...module.produces].map(field=>[field,module.id])));
        const dependencies=new Map();
        for(const module of this.#modules) {
            const inputs=new Set();
            for(const field of module.requires) {
                const provider=[...providers].find(([name])=>within(field,name))?.[1];
                if(!provider&&initial&&![...initial].some(name=>within(field,name)))
                    throw new Error(`missing input ${field} for ${module.id}`);
                if(provider&&provider!==module.id)inputs.add(provider);
            }
            dependencies.set(module.id,inputs);
        }
        const remaining=[...this.#modules].sort(compareModules);
        const ordered=[];
        while(remaining.length) {
            const next=remaining.findIndex(module=>dependencies.get(module.id).size===0);
            if(next===-1)throw new Error('module dependency cycle');
            const [module]=remaining.splice(next,1);
            ordered.push(module);
            for(const inputs of dependencies.values())inputs.delete(module.id);
        }
        return ordered;
    }
}
