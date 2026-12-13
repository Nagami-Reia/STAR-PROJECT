import assert from 'node:assert/strict';
import test from 'node:test';
import {assertAllocation, candidate, runLongHorizon, syntheticAuthority} from './benchmark.mjs';
import {createFixture} from './fixtures.mjs';
import {ContractMarket} from './market.mjs';

function setup({total = 10, stock = 15, config = {}, snapshot} = {}) {
    const settings = {npc: false, reviewSeconds: 30, historySeconds: 60, ...config};
    const authority = syntheticAuthority({total, stock, snapshot: snapshot?.authority});
    const market = new ContractMarket({authority, config: settings, snapshot: snapshot?.market});
    return {
        authority, market, settings,
        event(event, at = market.worldTime) {
            market.enqueueWorldEvent(at, event);
            market.advanceTo(at);
        },
        publish(id, overrides) {
            const result = market.publish(candidate(id, overrides));
            assert.equal(result.success, true, JSON.stringify(result));
            return result.offer;
        },
        save: () => JSON.parse(JSON.stringify({market: market.save(), authority: authority.save()})),
    };
}

const acceptance = (id, patch = {}) => ({contractId: id, carrierId: 'player-1', carrierType: 'Player',
    expectedContractVersion: 1, expectedQuoteVersion: 1, idempotencyKey: 'accept/' + id, ...patch});
const water = quantity => [{cargoId: 'water', quantity}];
const ids = result => result.items.map(offer => offer.contractId);

test('registry, publication and duplicate identities', () => {
    const {authority, market, publish} = setup();
    assert.deepEqual(market.queryOffers().items, []);
    const offer = publish('alpha', {cargoLines: water(4)});
    assert.equal(offer.marketStatus, 'Available');
    assert.equal(offer.massKg, 80);
    assert.equal(offer.volumeM3, 0.08);
    assert.deepEqual(market.getOffer('alpha'), offer);
    assert.equal(market.publish(candidate('alpha')).reason, 'DuplicateContract');
    assert.equal(assertAllocation(market, authority).offered, 4);
    assert.equal(authority.available('hub', 'water'), 15);
});

test('invalid offers return structured rejections and leave allocations unchanged', () => {
    const {authority, market} = setup();
    const cases = [
        [{schemaVersion: 0}, 'InvalidSchema'],
        [{originNodeId: 'unknown'}, 'InvalidOrigin'],
        [{destinationNodeId: 'unknown'}, 'InvalidDestination'],
        [{demandId: 'unknown'}, 'UnknownDemand'],
        [{quotedReward: -1}, 'InvalidQuotation'],
        [{expiresAt: 0}, 'InvalidSchedule'],
        [{cargoLines: water(0)}, 'InvalidCargo'],
        [{cargoLines: [...water(1), ...water(1)]}, 'InvalidCargo'],
        [{cargoLines: water(11)}, 'InsufficientDemand'],
    ];
    for (const [i, [overrides, reason]] of cases.entries()) {
        const result = market.publish(candidate('invalid-' + i, overrides));
        assert.equal(result.success, false);
        assert.equal(result.reason, reason);
    }
    assert.equal(assertAllocation(market, authority).offered, 0);
    assert.equal(market.getMarketStatistics().published, 0);
});

test('demand allocation and supply exposure cap offers and release on withdrawal', () => {
    const {authority, market, publish} = setup({stock: 8});
    publish('first', {cargoLines: water(6)});
    assert.equal(market.publish(candidate('demand-over', {cargoLines: water(5)})).reason, 'AllocationConflict');
    assert.equal(market.publish(candidate('supply-over', {cargoLines: water(3)})).reason, 'InsufficientSupply');
    publish('second', {cargoLines: water(2)});
    assert.equal(assertAllocation(market, authority).unassigned, 2);
    assert.ok(market.withdraw('first', 'TestWithdrawal').success);
    assert.equal(market.getOffer('first').marketStatus, 'Withdrawn');
    assert.equal(assertAllocation(market, authority).offered, 2);
    assert.equal(authority.available('hub', 'water'), 8);
});

test('demand increase permits publication and reduction retires conflicting offers', () => {
    const {authority, market, publish, event} = setup();
    publish('first', {cargoLines: water(8)});
    event({type: 'DemandUpdated', delta: 4}, 1);
    assert.equal(assertAllocation(market, authority).unassigned, 6);
    publish('second', {cargoLines: water(5)});
    event({type: 'DemandUpdated', delta: -5}, 2);
    assert.equal(market.getOffer('first').marketStatus, 'Available');
    assert.equal(market.getOffer('second').marketStatus, 'Withdrawn');
    assert.equal(assertAllocation(market, authority).unassigned, 1);
    market.advanceTo(100);
    assert.equal(market.demandAllocation('supply').lines[0].total, 9);
});

test('expiry releases exposure, prevents acceptance and archives on schedule', () => {
    const {authority, market, publish} = setup();
    publish('short', {expiresAt: 10, minDisplaySeconds: 0});
    market.advanceTo(10);
    assert.equal(market.getOffer('short').marketStatus, 'Expired');
    assert.equal(market.requestAssignment(acceptance('short')).success, false);
    assert.equal(assertAllocation(market, authority).offered, 0);
    market.advanceTo(70);
    assert.equal(market.getOffer('short').marketStatus, 'Archived');
    assert.ok(market.getOfferHistory('short').some(event => event.eventType === 'OfferExpired'));
    assert.equal(market.publish(candidate('short')).reason, 'DuplicateContract');
});

test('offer revision versions terms and quotes independently and rejects a stale quote', () => {
    const {authority, market, publish, event} = setup();
    publish('revise');
    event({type: 'MarketPriceChanged', multiplier: 1.25});
    assert.equal(market.getOffer('revise').quotedReward, 125);
    assert.equal(market.getOffer('revise').contractVersion, 1);
    const stale = market.requestAssignment(acceptance('revise'));
    assert.equal(stale.reason, 'VersionConflict');
    assert.deepEqual(stale.details, {contractVersion: 1, quoteVersion: 2});
    const revision = market.revise('revise', {cargoLines: water(3), expiresAt: 100});
    assert.equal(revision.offer.contractVersion, 2);
    assert.equal(revision.offer.quoteVersion, 2);
    assert.equal(assertAllocation(market, authority).offered, 3);
    assert.ok(market.requestAssignment(acceptance('revise', {expectedContractVersion: 2, expectedQuoteVersion: 2})).success);
    event({type: 'MarketPriceChanged', multiplier: 1.5});
    assert.equal(market.getOffer('revise').quotedReward, 125);
    assert.equal(market.revise('revise', {quotedReward: 150}).success, false);
    assert.equal(market.publish(candidate('revise')).reason, 'DuplicateContract');
    market.advanceTo(120);
    assert.equal(market.getOffer('revise').marketStatus, 'AssignedToPlayer');
});

test('route closure and inventory shortage revalidate affected offers', () => {
    const {authority, market, publish, event} = setup({total: 15});
    publish('old', {cargoLines: water(6)});
    event({type: 'InventoryChanged', delta: -8}, 1);
    assert.equal(assertAllocation(market, authority).offered, 6);
    event({type: 'InventoryChanged', delta: -2}, 2);
    assert.equal(market.getOffer('old').reason, 'InsufficientSupply');
    publish('route', {cargoLines: water(4)});
    event({type: 'RouteAvailabilityChanged', available: false}, 3);
    assert.equal(market.getOffer('route').reason, 'RouteClosed');
    assert.equal(assertAllocation(market, authority).offered, 0);
});

test('NPC competition respects display time and queued closure wins a same-time race', () => {
    const {authority, market, publish} = setup({config: {npc: true, npcWindowSeconds: 0}});
    publish('npc');
    publish('player');
    publish('blocked', {minDisplaySeconds: 60});
    assert.equal(market.requestAssignment(acceptance('npc', {carrierType: 'NPC'})).reason, 'MinimumDisplayTime');
    assert.ok(market.requestAssignment(acceptance('player')).success);
    market.advanceTo(30);
    assert.equal(market.getOffer('npc').marketStatus, 'AssignedToNPC');
    assert.equal(market.getOffer('player').marketStatus, 'AssignedToPlayer');
    market.enqueueWorldEvent(60, {type: 'RouteAvailabilityChanged', available: false});
    market.advanceTo(60);
    assert.equal(market.getOffer('blocked').marketStatus, 'Withdrawn');
    assert.equal(assertAllocation(market, authority).inTransit, 2);
});

test('competing assignment and identical retry create exactly one authority shipment', () => {
    const {market, authority, publish} = setup();
    publish('race', {cargoLines: water(2)});
    const request = acceptance('race');
    const prepared = market.prepareAssignment(request);
    assert.ok(prepared.success && prepared.pending);
    assert.equal(assertAllocation(market, authority).reserved, 2);
    assert.equal(market.requestAssignment(acceptance('race', {carrierId: 'player-2',
        idempotencyKey: 'competing'})).reason, 'AssignmentConflict');
    const committed = market.commitAssignment(prepared.assignmentId);
    assert.ok(committed.success);
    assert.deepEqual(market.requestAssignment(request), committed);
    assert.equal(market.requestAssignment({...request, carrierId: 'other'}).reason, 'IdempotencyConflict');
    assert.equal(Object.keys(authority.save().transactions).length, 1);
    assert.equal(assertAllocation(market, authority).inTransit, 2);
});

test('prepare and commit failures release temporary inventory and are retry-safe', () => {
    const {market, authority, publish, event} = setup();
    for (const [stage, reason] of [['prepare', 'InjectedPrepareFailure'], ['commit', 'InjectedCommitFailure']]) {
        publish(stage, {cargoLines: water(2)});
        event({type: 'AssignmentFailure', stage});
        const request = acceptance(stage);
        assert.equal(market.requestAssignment(request).reason, reason);
        assert.equal(market.getOffer(stage).marketStatus, 'Available');
        assert.equal(assertAllocation(market, authority).reserved, 0);
        assert.equal(market.requestAssignment(request).reason, reason);
        assert.ok(market.requestAssignment({...request, idempotencyKey: 'retry/' + stage}).success);
    }
    assert.equal(assertAllocation(market, authority).inTransit, 4);
});

test('query filters, sorts, paginates and returns detached views', () => {
    const {market, publish, save} = setup();
    for (const [id, reward] of [['bravo', 250], ['charlie', 100], ['alpha', 250]]) publish(id, {quotedReward: reward});
    const initial = save();
    const options = {originNodeId: 'hub', destinationNodeId: 'mine', demandId: 'supply', region: 'M1',
        planet: 'Meridian', cargoId: 'water', cargoCategory: 'food', cargoTier: 1, minMassKg: 20,
        maxMassKg: 20, minReward: 100, maxReward: 250, sort: 'quotedReward', order: 'desc'};
    const page = market.queryOffers({...options, limit: 1});
    assert.equal(page.total, 3);
    assert.deepEqual(ids(page), ['alpha']);
    assert.deepEqual(ids(market.queryOffers({...options, offset: 1, limit: 2})), ['bravo', 'charlie']);
    assert.equal(market.queryOffers({...options, offset: 3, limit: 1}).items.length, 0);
    assert.deepEqual(ids(market.getOffersByCargo('water')), ['alpha', 'bravo', 'charlie']);
    assert.throws(() => market.queryOffers({offset: -1}), RangeError);
    page.items[0].cargoLines[0].quantity = -50;
    assert.deepEqual(save(), initial);
});

test('JSON save/restore continues a queued deterministic schedule without duplicating offers', () => {
    const config = {npc: true, npcWindowSeconds: 25, seed: 98};
    const original = setup({config});
    original.publish('a');
    original.publish('b', {expiresAt: 100, npc: false});
    original.market.enqueueWorldEvent(45, {type: 'MarketPriceChanged', multiplier: 1.2});
    original.market.advanceTo(20);
    const restored = setup({config, snapshot: original.save()});
    for (const run of [original, restored]) run.market.advanceTo(110);
    assert.deepEqual(restored.save(), original.save());
    assert.equal(new Set(restored.save().market.used).size, 2);
});

test('restore rolls back pending reservations and reconciles durable authority commits', () => {
    for (const committed of [false, true]) {
        const original = setup();
        original.publish('pending', {cargoLines: water(3)});
        const request = acceptance('pending');
        const pending = original.market.prepareAssignment(request);
        assert.ok(pending.pending);
        if (committed) assert.ok(original.authority.commit(pending.assignmentId).success);
        const restored = setup({snapshot: original.save()});
        const allocation = assertAllocation(restored.market, restored.authority);
        assert.equal(allocation.reserved, 0);
        assert.equal(restored.market.getMarketStatistics().pending, 0);
        assert.equal(restored.market.getOffer('pending').marketStatus, committed ? 'AssignedToPlayer' : 'Available');
        assert.equal(restored.market.requestAssignment(request).success, committed);
        assert.equal(allocation.inTransit, committed ? 3 : 0);
        assert.equal(allocation.offered, committed ? 0 : 3);
    }
});

test('large time step matches daily processing including retained events and economic state', () => {
    const daily = runLongHorizon(30);
    const jump = runLongHorizon(30, {singleAdvance: true});
    assert.deepEqual(jump.snapshot, daily.snapshot);
    assert.deepEqual(jump.authoritySnapshot, daily.authoritySnapshot);
});

test('365-day synthetic market stays balanced and terminal history remains bounded', () => {
    const {report, snapshot} = runLongHorizon(365);
    assert.equal(report.days, 365);
    assert.ok(report.published > 3000);
    assert.ok(report.npcAssignmentRate > 0.65 && report.npcAssignmentRate < 0.85);
    assert.ok(report.emptySeconds > 0);
    assert.equal(report.pendingTransactions, 0);
    assert.ok(report.marketEventsRetained <= snapshot.config.eventLimit);
    assert.ok(report.archivedOffersRetained <= snapshot.config.eventLimit);
    assert.ok(report.liveOfferRecords < 100);
});

test('developer fixture delivers an NPC shipment after restore without duplicating inventory', () => {
    const fixture = createFixture('normal', {config: {npc: false, minDisplaySeconds: 0}});
    const {authority, market} = fixture;
    const [offer] = market.getOffersByDemand('supply').items;
    const [{cargoId, quantity}] = offer.cargoLines;
    market.advanceTo(offer.publishedAt + (offer.minDisplaySeconds ?? 0));
    const originBefore = authority.inventory(offer.originNodeId, cargoId).physical;
    const destinationBefore = authority.inventory(offer.destinationNodeId, cargoId).physical;
    const acceptanceResult = fixture.assignNPC(offer.contractId);
    assert.ok(acceptanceResult.success, JSON.stringify(acceptanceResult));
    const [shipment] = authority.shipments();
    assert.equal(shipment.shipmentId, acceptanceResult.assignmentId);
    assert.equal(shipment.status, 'InTransit');
    assert.equal(authority.inventory(offer.originNodeId, cargoId).physical, originBefore - quantity);
    const restored = createFixture('normal', {snapshot: JSON.parse(JSON.stringify(fixture.save()))});
    for (const run of [fixture, restored]) {
        run.market.advanceTo(shipment.arrivalAt);
        assert.equal(run.authority.shipments()[0].status, 'Delivered');
        assert.equal(run.authority.inventory(offer.destinationNodeId, cargoId).physical, destinationBefore + quantity);
        const row = run.market.demandAllocation(offer.demandId).lines.find(line => line.cargoId === cargoId);
        assert.equal(row.total, row.offered + row.reserved + row.inTransit + row.delivered + row.cancelled + row.unassigned);
        assert.equal(row.delivered, quantity);
    }
    assert.deepEqual(restored.save(), fixture.save());
});
