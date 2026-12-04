const clone=value=>structuredClone(value);
export class StateStore {
    #value;
    constructor(initial={}) { this.#value=clone(initial); }
    read(namespace) { return namespace===undefined?clone(this.#value):clone(this.#value[namespace]); }
    has(namespace) {
        if(Object.hasOwn(this.#value,namespace))return this.#value[namespace]!==undefined;
        let value=this.#value;
        for(const segment of namespace.split('.')){
            if(value==null||!Object.hasOwn(value,segment))return false;
            value=value[segment];
        }
        return value!==undefined;
    }
    write(namespace,value) {
        if(typeof namespace!=='string'||!namespace) throw new TypeError('state namespace');
        this.#value[namespace]=clone(value);
    }
    mutate(namespace,update) { this.write(namespace,update(this.read(namespace))); }
    snapshot() { return clone(this.#value); }
    restore(value) { if(!value||typeof value!=='object'||Array.isArray(value))throw new TypeError('state snapshot');this.#value=clone(value); }
}
