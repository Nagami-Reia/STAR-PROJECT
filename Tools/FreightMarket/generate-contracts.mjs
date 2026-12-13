import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const path = name => fileURLToPath(new URL(name, import.meta.url));
const sources = ['InventoryResupply', 'ProductionOutput', 'ConsumerOrder', 'ScheduledShipment',
    'EquipmentReplacement', 'EmergencyRequest', 'Redistribution', 'ReturnLogistics'];
const sizes = ['XS', 'S', 'M', 'L', 'XL', 'XXL'];
const services = ['Economy', 'Standard', 'Priority', 'Express', 'Critical', 'Scheduled', 'Dedicated'];

function requireThat(condition, label) {
    if (!condition) throw new Error('Invalid snapshot field: ' + label);
}
const id = value => typeof value === 'string' && /^[A-Za-z0-9._:/-]{1,120}$/.test(value);
const integer = (value, min = 0, max = 2147483647) => Number.isInteger(value) && value >= min && value <= max;
const number = (value, minimum = 0) => Number.isFinite(value) && value >= minimum;
const array = (value, max) => Array.isArray(value) && value.length <= max;

function protocol(snapshot) {
    requireThat(snapshot?.schemaVersion === 1 && integer(snapshot.seed, 0, 4294967295) && integer(snapshot.marketEpoch) &&
        integer(snapshot.offerLimit, 0, 10000) && integer(snapshot.maxShipmentUnits, 1, 1000) && number(snapshot.now), 'header');
    requireThat(array(snapshot.tierWeights, 5) && snapshot.tierWeights.length === 5 &&
        snapshot.tierWeights.every(value => integer(value, 0, 10000)), 'tierWeights');
    requireThat(array(snapshot.sizeLimitsKg, 5) && snapshot.sizeLimitsKg.length === 5 &&
        snapshot.sizeLimitsKg.every((value, i) => number(value, .001) && (!i || value > snapshot.sizeLimitsKg[i-1])), 'sizeLimitsKg');
    requireThat(array(snapshot.demands, 10000) && array(snapshot.stocks, 10000) && array(snapshot.lanes, 50000), 'collections');
    const { demands, stocks, lanes } = snapshot;
    const demandIndex = new Map(), stockIndex = new Map(), laneKeys = new Set();
    const rows = [[snapshot.seed, snapshot.marketEpoch, snapshot.offerLimit, snapshot.maxShipmentUnits, snapshot.now],
        snapshot.tierWeights, snapshot.sizeLimitsKg, [demands.length, stocks.length, lanes.length]];
    for (const [index, item] of demands.entries()) {
        requireThat(item && id(item.demandId) && id(item.cargoId) && id(item.destinationNodeId) &&
            sources.includes(item.sourceType) && integer(item.requestedQuantity) && integer(item.reservedQuantity) &&
            integer(item.offeredQuantity) && integer(item.priority, 0, 100) &&
            number(item.earliestPickup) && number(item.requiredDelivery) && integer(item.worldStateVersion) &&
            !demandIndex.has(item.demandId), 'demand ' + index);
        demandIndex.set(item.demandId, index);
        rows.push([item.demandId, item.cargoId, item.destinationNodeId, sources.indexOf(item.sourceType),
            item.requestedQuantity, item.reservedQuantity, item.offeredQuantity, item.priority,
            item.earliestPickup, item.requiredDelivery, item.worldStateVersion]);
    }
    for (const [index, item] of stocks.entries()) {
        requireThat(item && id(item.stockId) && id(item.originNodeId) && id(item.cargoId) &&
            integer(item.availableQuantity) && integer(item.offeredQuantity) && !stockIndex.has(item.stockId) &&
            !stockIndex.has(JSON.stringify([item.originNodeId, item.cargoId])), 'stock ' + index);
        stockIndex.set(item.stockId, index);
        stockIndex.set(JSON.stringify([item.originNodeId, item.cargoId]), index);
        rows.push([item.originNodeId, item.cargoId, item.availableQuantity, item.offeredQuantity]);
    }
    for (const [index, item] of lanes.entries()) {
        requireThat(item && id(item.demandId) && id(item.stockId) && demandIndex.has(item.demandId) && stockIndex.has(item.stockId) &&
            number(item.unitKg, .000001) && number(item.unitM3, .000001) && number(item.vehicleKg, .000001) &&
            number(item.vehicleM3, .000001) && number(item.durationSeconds, .001) && integer(item.tier, 1, 5) &&
            integer(item.packageUnits, 1, 1000) && integer(item.maxUnits, 1, 1000) && typeof item.feasible === 'boolean' &&
            array(item.services, 7) && item.services.every(service => service && services.includes(service.id) &&
                integer(service.weight, 0, 10000)) && new Set(item.services.map(service => service.id)).size === item.services.length,
            'lane ' + index);
        const key = item.demandId + ' ' + item.stockId;
        requireThat(!laneKeys.has(key), 'duplicate lane ' + index);
        laneKeys.add(key);
        rows.push([demandIndex.get(item.demandId), stockIndex.get(item.stockId), item.unitKg, item.unitM3,
            item.vehicleKg, item.vehicleM3, item.durationSeconds, item.tier, item.packageUnits, item.maxUnits,
            Number(item.feasible), item.services.length, ...item.services.flatMap(service => [service.id, service.weight])]);
    }
    return { text: rows.map(row => row.join(' ')).join('\n') + '\n', demandIndex, stockIndex };
}

const inputFile = process.argv[2] ?? path('example-snapshot.json');
const directory = mkdtempSync(join(tmpdir(), 'star-contract-generator-cli-'));
try {
    const snapshot = JSON.parse(readFileSync(inputFile, 'utf8'));
    const { text, demandIndex, stockIndex } = protocol(snapshot);
    const binary = join(directory, process.platform === 'win32' ? 'generator-cli.exe' : 'generator-cli');
    const build = spawnSync(process.env.CXX || 'c++', [
        '-std=c++17', '-O2', path('contract-generator-cli.cpp'),
        path('../../Source/StarProject/Logistics/ContractGenerator.cpp'), '-o', binary
    ], { encoding: 'utf8' });
    if (build.error || build.status !== 0) throw new Error(build.error?.message ?? build.stderr);
    const answer = spawnSync(binary, [], { encoding: 'utf8', input: text, maxBuffer: 8 * 1024 * 1024 });
    if (answer.error || answer.status !== 0) throw new Error(answer.error?.message ?? 'Could not read the generator snapshot.');
    const [diagnosticRow, ...planRows] = answer.stdout.trim().split('\n');
    const [reason, demands, stock, route, service, capacity] = diagnosticRow.trim().split(/\s+/);
    const diagnostics = { reason, demandsWithWork: Number(demands), stockBlocked: Number(stock),
        routeBlocked: Number(route), serviceBlocked: Number(service), capacityBlocked: Number(capacity) };
    const plans = planRows.filter(Boolean).map(row => {
        const [planningId, serviceType, laneIndex, quantity, size, outstanding, supply] = row.trim().split(/\s+/);
        const lane = snapshot.lanes[Number(laneIndex)];
        const need = snapshot.demands[demandIndex.get(lane.demandId)];
        const stock = snapshot.stocks[stockIndex.get(lane.stockId)];
        return { planningId, serviceType, quantity: Number(quantity), shipmentSize: sizes[Number(size)],
            demandId: need.demandId, sourceType: need.sourceType, worldStateVersion: need.worldStateVersion,
            cargoId: need.cargoId, originNodeId: stock.originNodeId, destinationNodeId: need.destinationNodeId,
            outstandingBefore: Number(outstanding), originAvailableBefore: Number(supply) };
    });
    process.stdout.write(JSON.stringify({ schemaVersion: 2, kind: "shipmentPlans", marketEpoch: snapshot.marketEpoch, diagnostics, plans }, null, 2) + '\n');
} catch (error) {
    process.stderr.write(error.message + '\n');
    process.exitCode = 1;
} finally {
    rmSync(directory, { recursive: true, force: true });
}
