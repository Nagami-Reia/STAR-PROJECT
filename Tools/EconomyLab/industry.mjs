import { prepareNetwork } from './network.mjs';

export const profileKey = ({ type }) => type === 'Distribution' ? 'Hub' : type === 'Processing' ? 'Medium' : 'Small';

export function validateIndustry(config) {
    const rules = config?.industry;
    if (!rules?.profiles || !Number.isInteger(rules.tickSeconds) || rules.tickSeconds < 1 ||
        !Number.isInteger(rules.npcEveryTicks) || rules.npcEveryTicks < 0 ||
        !Number.isInteger(rules.npcUnits) || rules.npcUnits < 0) throw new Error('Invalid industry tick or NPC capacity.');
    const ids = new Set(config.cargo.map(item => item.id));
    const validate = (values, field, minimum = 0) => {
        for (const [id, value] of Object.entries(values ?? {})) {
            if (!ids.has(id) || !Number.isInteger(value) || value < minimum || value > 10000)
                throw new Error(field + ' has an invalid cargo or unit count: ' + id);
        }
    };
    for (const [type, profile] of Object.entries(rules.profiles)) {
        for (const field of ['seed', 'imports', 'targets', 'consumption']) validate(profile[field], type + ' ' + field);
        for (const recipe of profile.recipes ?? []) {
            if (!recipe.id || !Object.keys(recipe.inputs ?? {}).length || !Object.keys(recipe.outputs ?? {}).length ||
                !Number.isInteger(recipe.cycles) || recipe.cycles < 1)
                throw new Error(type + ' contains an incomplete recipe.');
            validate(recipe.inputs, recipe.id + ' inputs', 1);
            validate(recipe.outputs, recipe.id + ' outputs', 1);
        }
    }
    return rules;
}

export function createIndustry(document, config) {
    const network = prepareNetwork(document);
    const rules = validateIndustry(config);
    const nodes = [...network.nodes.values()].sort((a, b) => a.id.localeCompare(b.id));
    const stores = new Map(nodes.map(node => [node.id, { ...(node.inventory ?? {}) }]));
    const flows = new Map(nodes.map(node => [node.id, { ...(node.flows ?? {}) }]));
    const shipments = (document.npcShipments ?? []).map(row => ({ ...row }));
    let tick = document.industryTick ?? Math.floor((document.worldSeconds ?? 0) / rules.tickSeconds);
    let nextShipment = document.nextNpcShipmentId ?? 1;
    const profile = node => rules.profiles[profileKey(node)] ?? {};
    const quantity = (id, cargo) => stores.get(id)?.[cargo] ?? 0;
    const capacity = node => node.storagePerCargo ?? 32;
    const space = (node, cargo) => Math.max(0, capacity(node) - quantity(node.id, cargo));
    const post = (node, cargo, flow, amount) => {
        if (!amount) return;
        const store = stores.get(node.id);
        const log = flows.get(node.id);
        store[cargo] = (store[cargo] ?? 0) + amount;
        const key = cargo + '/' + flow;
        log[key] = (log[key] ?? 0) + Math.abs(amount);
    };
    const need = (node, cargo) => Math.max(0, Math.min(space(node, cargo),
        (profile(node).targets?.[cargo] ?? 0) - quantity(node.id, cargo)) -
        shipments.filter(job => job.destination === node.id && job.cargo === cargo).reduce((sum, job) => sum + job.units, 0));
    const dispatch = time => {
        if (!rules.npcEveryTicks || tick % rules.npcEveryTicks !== 0) return;
        const start = (tick / rules.npcEveryTicks - 1) % nodes.length;
        for (let i = 0; i < nodes.length; i++) {
            const to = nodes[(start + i) % nodes.length];
            for (const cargo of Object.keys(profile(to).targets ?? {}).sort()) {
                const demand = need(to, cargo);
                if (demand < 2) continue;
                for (const from of nodes) {
                    if (from.id === to.id || from.region !== to.region) continue;
                    const edge = network.outbound.get(from.id).get(to.id);
                    const units = Math.min(Math.floor(demand / 2), Math.floor(quantity(from.id, cargo) / 2), rules.npcUnits);
                    if (!edge || units < 1) continue;
                    shipments.push({ id: nextShipment++, origin: from.id, destination: to.id, cargo, units,
                        departure: time, arrival: time + edge.travelSeconds + (edge.handlingSeconds ?? 0) });
                    post(from, cargo, 'npcDepartures', -units);
                    return;
                }
            }
        }
    };
    function step() {
        const now = ++tick * rules.tickSeconds;
        for (let i = shipments.length - 1; i >= 0; i--) {
            const job = shipments[i];
            const node = network.nodes.get(job.destination);
            if (!node || job.arrival > now || space(node, job.cargo) < job.units) continue;
            post(node, job.cargo, 'npcArrivals', job.units);
            shipments.splice(i, 1);
        }
        for (const node of nodes) {
            const p = profile(node);
            for (const [cargo, count] of Object.entries(p.consumption ?? {}))
                post(node, cargo, 'consumed', -Math.min(quantity(node.id, cargo), count));
            for (const [cargo, count] of Object.entries(p.imports ?? {}))
                post(node, cargo, 'externalImports', Math.min(space(node, cargo), count));
            for (const recipe of p.recipes ?? []) {
                if (tick % (recipe.ticksPerCycle ?? 1)) continue;
                const inputs = Object.entries(recipe.inputs);
                const outputs = Object.entries(recipe.outputs);
                const cycles = Math.min(recipe.cycles,
                    ...inputs.map(([cargo, count]) => Math.floor(quantity(node.id, cargo) / count)),
                    ...outputs.map(([cargo, count]) => Math.floor(space(node, cargo) / count)));
                if (cycles <= 0) continue;
                for (const [cargo, count] of inputs) post(node, cargo, 'recipeInputs', -cycles * count);
                for (const [cargo, count] of outputs) post(node, cargo, 'produced', cycles * count);
            }
        }
        dispatch(now);
    }
    return { network, nodes, stores, flows, shipments, need, step, tickSeconds: rules.tickSeconds,
        get time() { return tick * rules.tickSeconds; } };
}
