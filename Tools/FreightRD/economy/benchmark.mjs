import assert from 'node:assert/strict';
import {writeFileSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
import {ContractMarket} from '../../MarketRuntimeLab/market.mjs';

const DAY = 86_400;
const MiB = 1024 ** 2;
const round = value => Number(value.toFixed(3));
const measure = operation => {
    const start = performance.now();
    const value = operation();
    return {value, milliseconds: round(performance.now() - start)};
};
const heat = () => {
    globalThis.gc?.();
    return round(process.memoryUsage().heapUsed / MiB);
};

// An isolated authority with explicit stock, demand, reservation and delivery transitions.
export function syntheticAuthority({total = 100, stock = 100, snapshot} = {}) {
    const state = snapshot ? structuredClone(snapshot) : {
        total, stock, version: 1, closed: false, multiplier: 1, failStage: null, transactions: {},
    };
    const records = () => Object.values(state.transactions);
    const unitsIn = status => records().filter(tx => tx.status === status)
        .reduce((sum, tx) => sum + tx.units, 0);
    const line = () => ({cargoId: 'water', total: state.total, reserved: unitsIn('Prepared'),
        inTransit: unitsIn('Committed'), delivered: unitsIn('Delivered'), cancelled: 0});
    const available = () => state.stock - unitsIn('Prepared');
    const success = {success: true};
    return {
        save: () => structuredClone(state),
        node: id => ['hub', 'mine'].includes(id) ? {id, region: 'M1', planet: 'Meridian', open: true} : null,
        cargo: id => id === 'water' ? {id, massKg: 20, volumeM3: 0.02, category: 'food', tier: 1} : null,
        demand: id => id === 'supply' ? {id, version: state.version, destinationNodeId: 'mine', lines: [line()]} : null,
        demandIds: () => ['supply'],
        available,
        route: () => ({available: !state.closed, reason: 'RouteClosed'}),
        npcCarrier: () => 'npc-1',
        quotation: offer => ({quotedReward: Math.round(100 * offer.cargoLines[0].quantity * state.multiplier),
            referenceCost: 10}),
        hasReferences: id => records().some(tx => tx.contractId === id && ['Committed', 'Delivered'].includes(tx.status)),
        transaction: id => state.transactions[id]?.status,
        prepare({assignmentId, contractSnapshot}) {
            if (state.failStage === 'prepare') {
                state.failStage = null;
                return {success: false, reason: 'InjectedPrepareFailure'};
            }
            const units = contractSnapshot.cargoLines[0].quantity;
            const allocation = line();
            if (units > available() || units > allocation.total - allocation.reserved - allocation.inTransit - allocation.delivered) {
                return {success: false, reason: 'ReservationConflict'};
            }
            state.transactions[assignmentId] = {status: 'Prepared', units, contractId: contractSnapshot.contractId};
            return success;
        },
        commit(id) {
            if (state.failStage === 'commit') {
                state.failStage = null;
                return {success: false, reason: 'InjectedCommitFailure'};
            }
            const tx = state.transactions[id];
            assert.equal(tx.status, 'Prepared');
            assert.ok(state.stock >= tx.units);
            state.stock -= tx.units;
            tx.status = 'Committed';
            return success;
        },
        abort(id) {
            const tx = state.transactions[id];
            if (tx?.status === 'Prepared') tx.status = 'Aborted';
            return success;
        },
        applyEvent(event) {
            switch (event.type) {
            case 'DemandUpdated':
                state.total += event.delta;
                state.version++;
                return {demandIds: ['supply']};
            case 'InventoryChanged':
                state.stock += event.delta;
                return {nodeIds: ['hub']};
            case 'RouteAvailabilityChanged':
                state.closed = !event.available;
                return {nodeIds: ['hub', 'mine']};
            case 'MarketPriceChanged':
                state.multiplier = event.multiplier;
                return event.contractIds ? {contractIds: event.contractIds} : {nodeIds: ['hub']};
            case 'AssignmentFailure':
                state.failStage = event.stage;
                return {};
            case 'ShipmentArrived':
                for (const tx of records()) if (tx.status === 'Committed') tx.status = 'Delivered';
                return {demandIds: ['supply']};
            case 'DailyResupply':
                for (const [id, tx] of Object.entries(state.transactions)) {
                    if (tx.status !== 'Prepared') delete state.transactions[id];
                }
                state.total = event.units;
                state.stock = event.units;
                state.version++;
                return {demandIds: ['supply'], nodeIds: ['hub']};
            default:
                throw new Error('Unrecognized synthetic event: ' + event.type);
            }
        },
    };
}

export function candidate(contractId, overrides = {}) {
    return {schemaVersion: 1, contractId, demandId: 'supply', originNodeId: 'hub', destinationNodeId: 'mine',
        cargoLines: [{cargoId: 'water', quantity: 1}], quotedReward: 100, referenceCost: 10, serviceType: 'Regular',
        difficulty: 1, transportMode: 'Air', expiresAt: DAY, minDisplaySeconds: 30, ...overrides};
}

export function assertAllocation(market, authority) {
    const row = market.demandAllocation('supply').lines[0];
    for (const amount of Object.values(row).filter(Number.isInteger)) assert.ok(amount >= 0);
    assert.equal(row.total, row.offered + row.reserved + row.inTransit + row.delivered + row.cancelled + row.unassigned);
    assert.equal(row.offered, market.getSupplyExposure('hub', 'water'));
    assert.ok(authority.available('hub', 'water') >= row.offered);
    return row;
}

export function runLongHorizon(days, {singleAdvance = false} = {}) {
    const config = {seed: 73941, reviewSeconds: DAY, historySeconds: 7 * DAY, npcWindowSeconds: 0, eventLimit: 1200};
    const authority = syntheticAuthority({total: 0, stock: 0});
    const generator = ({lines}, now) => {
        if (now >= days * DAY || now % DAY !== 0 || !lines[0].unassigned) return [];
        return Array.from({length: lines[0].unassigned}, (_, i) => candidate(`${now / DAY}/${i}`, {
            expiresAt: now + 6 * 3600, npc: i % 4 !== 0, minDisplaySeconds: 120,
        }));
    };
    const market = new ContractMarket({authority, generator, config});
    for (let day = 0; day < days; day++) {
        market.enqueueWorldEvent(day * DAY, {type: 'DailyResupply', units: 8 + day % 5});
        market.enqueueWorldEvent(day * DAY + 5 * 3600, {type: 'ShipmentArrived'});
    }
    const dailyPublished = [];
    const start = performance.now();
    if (singleAdvance) {
        market.advanceTo(days * DAY);
        assertAllocation(market, authority);
    } else {
        for (let day = 1; day <= days; day++) {
            market.advanceTo(day * DAY - 1);
            assertAllocation(market, authority);
            dailyPublished.push(market.getMarketStatistics().published);
        }
        market.advanceTo(days * DAY);
    }
    const elapsedMilliseconds = round(performance.now() - start);
    const stats = market.getMarketStatistics();
    const snapshot = market.save();
    const row = assertAllocation(market, authority);
    assert.equal(stats.pending, 0);
    assert.equal(new Set(snapshot.used).size, snapshot.used.length);
    assert.equal(snapshot.used.length, stats.published);
    assert.equal(stats.counts.CarrierAssigned + stats.counts.OfferExpired, stats.published);
    assert.equal(stats.available, 0);
    const peakDailyPublished = Math.max(...dailyPublished.map((value, i) => value - (dailyPublished[i - 1] ?? 0)));
    const report = {days, elapsedMilliseconds, published: stats.published, available: stats.available,
        peakDailyPublished: dailyPublished.length ? peakDailyPublished : null,
        expired: stats.counts.OfferExpired, expirationRate: round(stats.expiryRate),
        npcAssigned: stats.counts.CarrierAssigned, npcAssignmentRate: round(stats.counts.CarrierAssigned / stats.published),
        emptySeconds: stats.starvationSeconds, marketEventsRetained: stats.eventCount,
        archivedOffersRetained: stats.archiveCount, liveOfferRecords: snapshot.offers.length,
        identityRecords: snapshot.used.length, pendingTransactions: stats.pending, finalDemandBalance: row,
        saveBytes: Buffer.byteLength(JSON.stringify(snapshot)), heapUsedMiB: heat()};
    return {report, snapshot, authoritySnapshot: authority.save()};
}

export function runStress(concurrentOffers) {
    const config = {seed: 73941, reviewSeconds: DAY, eventLimit: 3000, npc: false};
    const authority = syntheticAuthority({total: concurrentOffers, stock: concurrentOffers});
    const heapBeforeMiB = heat();
    const build = measure(() => {
        const market = new ContractMarket({authority, config});
        for (let i = 1; i < concurrentOffers; i++) {
            assert.ok(market.publish(candidate('stress-' + i, {quotedReward: 100 + i % 31, expiresAt: DAY + 300})).success);
        }
        return market;
    });
    const market = build.value;
    const publish = measure(() => market.publish(candidate('stress-0', {expiresAt: DAY + 300})));
    assert.ok(publish.value.success);
    const singleEvent = measure(() => {
        market.enqueueWorldEvent(1, {type: 'MarketPriceChanged', multiplier: 1.15, contractIds: ['stress-0']});
        market.advanceTo(1);
    });
    assert.equal(market.getOffer('stress-0').quotedReward, 115);
    assert.equal(market.getOffer('stress-1').quotedReward, 101);
    const batchEvent = measure(() => {
        market.enqueueWorldEvent(2, {type: 'MarketPriceChanged', multiplier: 1.25});
        market.advanceTo(2);
    });
    assert.equal(market.getOffer('stress-0').quotedReward, 125);
    assert.equal(market.getOffer('stress-' + (concurrentOffers - 1)).quotedReward, 125);
    const query = measure(() => market.queryOffers({sort: 'quotedReward', order: 'desc', limit: 50}));
    assert.equal(query.value.total, concurrentOffers);
    const heapAtFullMarketMiB = heat();
    const save = measure(() => JSON.stringify(market.save()));
    const restore = measure(() => new ContractMarket({authority, config, snapshot: JSON.parse(save.value)}));
    assert.equal(restore.value.getMarketStatistics().available, concurrentOffers);
    assertAllocation(restore.value, authority);
    return {concurrentOffers, initialBuildOfferCount: concurrentOffers - 1, initialBuildMilliseconds: build.milliseconds,
        singlePublishMilliseconds: publish.milliseconds, singleEventMilliseconds: singleEvent.milliseconds,
        batchUpdateMilliseconds: batchEvent.milliseconds, queryAndSortMilliseconds: query.milliseconds,
        saveMilliseconds: save.milliseconds, saveBytes: Buffer.byteLength(save.value), restoreMilliseconds: restore.milliseconds,
        heapBeforeMiB, heapAtFullMarketMiB, heapAfterRestoreMiB: heat()};
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
    const command = 'node --expose-gc Tools/MarketRuntimeLab/benchmark.mjs Tools/MarketRuntimeLab/validation-results.json';
    const result = {dataset: 'Synthetic deterministic authority. No Meridian economy or Unreal runtime data.',
        horizonScenario: 'Daily stock and demand reset, six-hour offer lifetime, one in four offers excludes NPCs.',
        memoryMeasurement: 'Node process heap, including both market objects and serialized data after stress restore.',
        command, seed: 73941, runtime: process.version, os: process.platform, architecture: process.arch,
        explicitGC: typeof globalThis.gc === 'function', generatedAt: new Date().toISOString(),
        horizons: [1, 7, 30, 90, 365].map(days => runLongHorizon(days).report),
        stress: [100, 1000, 10000].map(runStress)};
    const json = JSON.stringify(result, null, 2) + '\n';
    if (process.argv[2]) writeFileSync(process.argv[2], json);
    else console.log(json);
}
