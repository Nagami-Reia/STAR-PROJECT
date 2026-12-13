import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { orderStops, prepareNetwork } from './network.mjs';
import { simulate } from './simulation.mjs';

const config = JSON.parse(readFileSync(new URL('../../Config/LogisticsEconomy.json', import.meta.url), 'utf8'));
const nodes = ['A', 'B', 'C', 'D'].map((id, i) => ({
    id, type: i === 0 ? 'Distribution' : 'Extraction', latitude: 0, longitude: i * 2
}));
const edges = nodes.flatMap((origin, i) => nodes.filter(destination => destination !== origin).map(destination => {
    const distance = Math.abs(i * 2 - destination.longitude) * 26;
    return { origin: origin.id, destination: destination.id, physicalKm: distance,
        travelSeconds: 240 + distance / 2, manualKm: 14, quantumEligible: true, operatingCostCents: 5000 };
}));
const document = { schemaVersion: 1, nodes, edges };
const network = prepareNetwork(document);
assert.deepEqual(orderStops(network, 'A', ['C', 'B', 'D', 'D']).map(edge => edge.destination), ['B', 'C', 'D']);
assert.deepEqual(orderStops(network, 'A', ['unreachable']), []);
assert.throws(() => prepareNetwork({ ...document, edges: [...edges, edges[0]] }), /duplicate/);
const results = simulate(config, { networkDocument: document, careers: 200, strategy: 'Batch Delivery' });
assert.equal(results.source, 'exported-network');
assert.equal(results.careers, 200);
assert.equal(results.summary.generated, 10000);
assert.ok(results.contracts.length > 100 && results.contracts.every(row => network.outbound.get(row.origin)?.has(row.destination)));
assert.ok(results.contracts.some(row => row.origin !== 'A'));
console.log('Verified network format, route feasibility, ordered stops, 200 careers and a 10,000-draw network fixture.');
