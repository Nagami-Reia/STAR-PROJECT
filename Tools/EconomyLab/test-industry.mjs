import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { performance } from 'node:perf_hooks';
import { createIndustry, profileKey, validateIndustry } from './industry.mjs';
import { prepareNetwork } from './network.mjs';
import { sensitivity } from './simulation.mjs';

const config = JSON.parse(readFileSync(new URL('../../Config/LogisticsEconomy.json', import.meta.url), 'utf8'));
validateIndustry(config);
function fixture(count) {
    const types = ['Distribution', 'Extraction', 'Processing'];
    const nodes = Array.from({ length: count }, (_, i) => {
        const node = { id: 'TEST-' + String(i).padStart(4, '0'), region: 1, type: types[i % 3],
            latitude: (i * 3.91) % 158 - 79, longitude: (i * 7.72) % 354 - 177, storagePerCargo: 32 };
        node.inventory = config.industry.profiles[profileKey(node)].seed;
        return node;
    });
    const edges = nodes.flatMap((origin, i) => Array.from({ length: Math.min(7, count - 1) }, (_, n) => {
        const destination = nodes[(i + n + 1) % count];
        return { origin: origin.id, destination: destination.id, physicalKm: (n + 1) * 70,
            travelSeconds: 240 + n * 4, handlingSeconds: 100, manualKm: 14, quantumEligible: true, operatingCostCents: 5000 };
    }));
    return { schemaVersion: 1, nodes, edges };
}

function totals(world, category) {
    const goods = {};
    for (const stock of world.stores.values())
        for (const [cargo, count] of Object.entries(stock)) goods[cargo] = (goods[cargo] ?? 0) + count;
    for (const inTransit of world.shipments)
        goods[inTransit.cargo] = (goods[inTransit.cargo] ?? 0) + inTransit.units;
    const aggregates = {};
    for (const ledger of world.flows.values())
        for (const [key, count] of Object.entries(ledger)) {
            const [cargo, flow] = key.split('/');
            const sign = ['consumed', 'recipeInputs'].includes(flow) ? -1 :
                ['externalImports', 'produced'].includes(flow) ? 1 : 0;
            aggregates[cargo] = (aggregates[cargo] ?? 0) + sign * count;
        }
    return category === 'flows' ? aggregates : goods;
}

const world = createIndustry(fixture(9), config);
const initial = totals(world);
for (const day of [1, 7, 30, 90, 365]) {
    const until = day * 86400;
    while (world.time < until) world.step();
    const actual = totals(world);
    const delta = totals(world, 'flows');
    for (const [cargo, count] of Object.entries(actual))
        assert.equal(count, (initial[cargo] ?? 0) + (delta[cargo] ?? 0), 'Cargo conservation: ' + cargo);
    assert.ok([...world.stores.values()].every(row => Object.values(row).every(units => units >= 0 && units <= 32)));
    const shortages = world.nodes.reduce((sum, node) => sum + config.cargo.filter(cargo => world.need(node, cargo.id) > 0).length, 0);
    console.log(`Day ${day}: ${shortages} node/cargo shortages, ${world.shipments.length} NPC loads, stock conserved.`);
}
assert.ok([...world.flows.values()].some(entry => Object.entries(entry).some(([key, amount]) => key.endsWith('/npcArrivals') && amount > 0)));
const sensitivityRows = sensitivity(config, { generated: 10000, careers: 20, strategy: 'Experienced' }, 'quantum');
assert.equal(sensitivityRows.length, 3);
assert.notEqual(sensitivityRows[0].summary.profitPerRealHourCents, sensitivityRows[2].summary.profitPerRealHourCents);
for (const size of [162, 500, 1000]) {
    const snapshot = fixture(size);
    const start = performance.now();
    const index = prepareNetwork(snapshot);
    const indexedAt = performance.now();
    const tested = createIndustry(snapshot, config);
    const tickStart = performance.now();
    for (let i = 0; i < 10; i++) tested.step();
    const elapsed = performance.now();
    assert.equal(index.nodes.size, size);
    const json = Buffer.byteLength(JSON.stringify(snapshot));
    console.log(`${size} synthetic nodes / ${snapshot.edges.length} edges: index ${(indexedAt - start).toFixed(2)} ms, mean tick ${((elapsed - tickStart) / 10).toFixed(2)} ms, snapshot ${json} bytes.`);
}
