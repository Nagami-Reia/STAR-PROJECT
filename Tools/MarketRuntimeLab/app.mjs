import { createFixture, fixtureNames } from './fixtures.mjs';

const $ = id => document.getElementById(id);
const pageSize = 25;
const timelineSize = 120;
const inputRowLimit = 150;
const assignableOfferLimit = 150;
const snapshotKey = 'star-project:market-runtime-lab:snapshot:v1';
const scenarioLabels = {
    normal: 'Regional resupply',
    industrial: 'Industrial haulage',
    shortage: 'Inventory shortage',
    volatile: 'Changing demand',
    competition: 'NPC competition',
    closure: 'Route closure',
    prices: 'Moving prices',
    empty: 'No demand',
    stress: 'High offer volume'
};
const number = new Intl.NumberFormat('en', { maximumFractionDigits: 2 });
let session;
let connectedFactory;
let mode = 'fixture';
let selection = null;
let selectedEvent = null;
let offset = 0;
let timer = null;
let savedSnapshot = null;
let currentOffers = [];
let currentEvents = [];
let demandRowsOpen = false;
let supplyRowsOpen = false;
let timelineOpen = false;
let activeSeed = 1;

function node(tag, content, className) {
    const element = document.createElement(tag);
    if (content !== undefined && content !== null) element.textContent = content;
    if (className) element.className = className;
    return element;
}

function formatted(value) {
    return value == null ? '—' : typeof value === 'number' ? number.format(value) : String(value);
}

function elapsed(seconds) {
    if (seconds == null) return '—';
    const total = Math.max(0, Math.floor(seconds));
    const hours = String(Math.floor(total / 3600) % 24).padStart(2, '0');
    const minutes = String(Math.floor(total / 60) % 60).padStart(2, '0');
    const remainder = String(total % 60).padStart(2, '0');
    const time = [hours, minutes, remainder].join(':');
    const days = Math.floor(total / 86400);
    return days ? `D${days} · ${time}` : time;
}

function named(id, get) {
    return get?.(id)?.name ?? id ?? '—';
}

function replaceOptions(id, entries, fallback = '') {
    const select = $(id);
    if (select.options.length === entries.length && entries.every(([value, name], i) =>
        select.options[i].value === value && select.options[i].textContent === name)) return;
    const previous = select.value;
    select.replaceChildren(...entries.map(([value, name]) => {
        const option = node('option', name);
        option.value = value;
        return option;
    }));
    if (entries.some(([value]) => value === previous)) select.value = previous;
    else if (entries.some(([value]) => value === fallback)) select.value = fallback;
}

function setFeedback(message = '', error = false) {
    $('feedback').textContent = message;
    $('feedback').dataset.error = String(error);
}

function summary(entries) {
    const dl = node('dl', null, 'kv');
    for (const [label, value] of entries) {
        const line = node('div');
        line.append(node('dt', label), node('dd', formatted(value)));
        dl.append(line);
    }
    return dl;
}

function offerLink(contractId, event = null) {
    const link = node('button', contractId, 'record-link');
    link.type = 'button';
    link.addEventListener('click', () => {
        selection = contractId;
        selectedEvent = event;
        if (mode === 'fixture' && Array.from($('event-offer').options).some(option => option.value === contractId)) {
            $('event-offer').value = contractId;
        }
        for (const row of $('offers').rows) row.dataset.selected = String(row.dataset.contractId === selection);
        renderInspector();
    });
    return link;
}

function renderRows(id, rows, columns, emptyMessage) {
    const tbody = $(id);
    const fragment = document.createDocumentFragment();
    for (const row of rows) {
        const tr = node('tr');
        if (row.contractId) {
            tr.dataset.contractId = row.contractId;
            tr.dataset.selected = String(row.contractId === selection);
        }
        for (const item of row.cells) {
            const td = node('td');
            td.append(item instanceof Node ? item : formatted(item));
            tr.append(td);
        }
        fragment.append(tr);
    }
    if (!rows.length) {
        const row = node('tr');
        const cell = node('td', emptyMessage, 'empty');
        cell.colSpan = columns;
        row.append(cell);
        fragment.append(row);
    }
    tbody.replaceChildren(fragment);
}

function renderMarket() {
    const { market, authority } = session;
    const status = $('offer-status').value;
    let result = market.queryOffers({ status, offset, limit: pageSize, order: 'desc' });
    if (offset >= result.total && offset) {
        offset = Math.max(0, Math.floor((result.total - 1) / pageSize) * pageSize);
        result = market.queryOffers({ status, offset, limit: pageSize, order: 'desc' });
    }
    currentOffers = result.items;
    const rows = result.items.map(offer => ({
        contractId: offer.contractId,
        cells: [
            offerLink(offer.contractId),
            offer.cargoLines.map(line => `${named(line.cargoId, id => authority.cargo(id))} ×${line.quantity}`).join(', '),
            named(offer.originNodeId, id => authority.node(id)),
            named(offer.destinationNodeId, id => authority.node(id)),
            `${formatted(offer.quotedReward)} CR`,
            elapsed(offer.publishedAt),
            elapsed(offer.expiresAt - market.worldTime),
            `${offer.contractVersion} / ${offer.quoteVersion}`,
            offer.marketStatus
        ]
    }));
    renderRows('offers', rows, 9, 'No offers match this status.');
    $('offer-count').textContent = result.total ? `${offset + 1}–${offset + rows.length} of ${formatted(result.total)} offers` : '0 offers';
    $('previous').disabled = offset === 0;
    $('next').disabled = offset + pageSize >= result.total;
    $('market-version').textContent = formatted(result.marketVersion);
}

function renderEconomy() {
    const { market, authority } = session;
    const demands = authority.demandIds?.() ?? [];
    const rows = [];
    for (const id of demandRowsOpen ? demands : demands.slice(0, inputRowLimit)) {
        const demand = market.demandAllocation(id);
        for (const line of demand?.lines ?? []) {
            rows.push({ cells: [id, demand.version, line.cargoId, line.total, line.unassigned, line.offered, line.reserved ?? 0,
                line.inTransit ?? 0, line.delivered ?? 0, line.cancelled ?? 0] });
        }
    }
    renderRows('demands', rows, 10, 'No facility demand.');
    $('demand-limit').hidden = demands.length <= inputRowLimit;
    $('demand-limit').textContent = demandRowsOpen ? 'Show first 150 demands' : `Show all ${formatted(demands.length)} demands`;
    const inventory = authority.inventoryRows?.() ?? [];
    const inventoryRows = (supplyRowsOpen ? inventory : inventory.slice(0, inputRowLimit)).map(row => ({
        cells: [row.nodeId, row.cargoId, row.physical, row.reserved, row.available, market.getSupplyExposure(row.nodeId, row.cargoId)]
    }));
    renderRows('inventory', inventoryRows, 6, 'No facility inventory returned.');
    $('inventory-limit').hidden = inventory.length <= inputRowLimit;
    $('inventory-limit').textContent = supplyRowsOpen ? 'Show first 150 inventory rows' : `Show all ${formatted(inventory.length)} inventory rows`;
}

function renderInspector() {
    const { market } = session;
    const root = $('inspector');
    if (!selection) {
        root.replaceChildren(node('p', 'Select an offer or a contract in the timeline.', 'muted'));
        return;
    }
    const offer = market.getOffer(selection);
    if (!offer) {
        root.replaceChildren(node('h3', selection));
        if (selectedEvent) {
            root.append(summary([
                ['Demand', selectedEvent.demandId], ['Status', selectedEvent.newStatus], ['Reason', selectedEvent.reason],
                ['Event', selectedEvent.eventType], ['Time', elapsed(selectedEvent.worldTime)]
            ]));
            if (selectedEvent.details != null) root.append(node('pre', JSON.stringify(selectedEvent.details, null, 2)));
        } else root.append(node('p', 'Offer details are unavailable.', 'muted'));
        return;
    }
    const demand = market.demandAllocation(offer.demandId);
    const exposure = offer.cargoLines.map(({ cargoId }) => [cargoId, market.getSupplyExposure(offer.originNodeId, cargoId)]);
    const history = market.getOfferHistory(selection);
    const list = node('ul', null, 'history');
    for (const entry of [...history].reverse()) {
        const item = node('li');
        const oldReward = entry.details?.oldTerms?.quotedReward;
        const newReward = entry.quotedReward ?? entry.details?.quotedReward;
        const quoteUpdate = entry.previousQuoteVersion != null && entry.quoteVersion != null && entry.previousQuoteVersion !== entry.quoteVersion
            ? `Quote ${entry.previousQuoteVersion} → ${entry.quoteVersion}` : null;
        const change = oldReward == null ? null : newReward == null ? `Previous reward ${formatted(oldReward)} CR`
            : `${formatted(oldReward)} → ${formatted(newReward)} CR`;
        item.append(node('time', elapsed(entry.worldTime)), [entry.eventType, entry.newStatus, entry.reason, quoteUpdate, change].filter(Boolean).join(' · '));
        list.append(item);
    }
    const rationale = offer.generationBasis ?? offer.generationContext ?? offer.reasonCodes;
    const generation = [];
    if (offer.generationReason) generation.push(node('p', offer.generationReason));
    if (rationale != null) generation.push(node('pre', typeof rationale === 'string' ? rationale : JSON.stringify(rationale, null, 2)));
    if (!generation.length) generation.push(node('p', 'No generation metadata supplied.', 'muted'));
    root.replaceChildren(
        node('h3', offer.contractId),
        summary([
            ['Status', offer.marketStatus], ['Reason', offer.reason], ['Demand ID', offer.demandId],
            ['Demand version', offer.demandVersion], ['Allocation ID', offer.allocationId],
            ['Contract version', offer.contractVersion], ['Quote version', offer.quoteVersion],
            ['Reward', `${formatted(offer.quotedReward)} CR`], ['Reference cost', `${formatted(offer.referenceCost)} CR`],
            ['Service', offer.serviceType], ['Transport', offer.transportMode]
        ]),
        node('h3', 'Generation basis'),
        ...generation,
        node('h3', 'Demand at publication'),
        offer.demandSnapshot ? node('pre', JSON.stringify(offer.demandSnapshot, null, 2)) : node('p', 'Original demand snapshot unavailable.', 'muted'),
        node('h3', 'Current demand allocation'),
        demand ? node('pre', JSON.stringify(demand, null, 2)) : node('p', 'Demand record unavailable.', 'muted'),
        node('h3', `Supply exposure at ${offer.originNodeId}`), summary(exposure),
        node('h3', 'Status and quote history'), list
    );
}

function renderTimeline() {
    currentEvents = session.market.getMarketEvents();
    const visible = timelineOpen ? currentEvents : currentEvents.slice(-timelineSize);
    const rows = visible.slice().reverse().map(event => ({
        cells: [
            elapsed(event.worldTime), event.details?.manualTest ? `${event.eventType} (test)` : event.eventType,
            event.contractId ? offerLink(event.contractId, event) : event.demandId,
            [event.previousStatus, event.newStatus].filter(Boolean).join(' → ') || null, event.reason
        ]
    }));
    renderRows('events', rows, 5, 'No market events yet.');
    $('timeline-count').textContent = `${formatted(visible.length)} of ${formatted(currentEvents.length)} retained events`;
    $('timeline-limit').hidden = currentEvents.length <= timelineSize;
    $('timeline-limit').textContent = timelineOpen ? 'Show latest 120 events' : 'Show all retained events';
}

function renderDiagnostics() {
    const stats = session.market.getMarketStatistics();
    const ratio = value => value == null ? '—' : `${formatted(100 * value)}%`;
    const ms = timing => timing?.count ? `${formatted(timing.totalMS / timing.count)} ms` : '—';
    const hours = stats.worldTime / 3600;
    $('diagnostics').replaceChildren(
        summary([
            ['Available offers', stats.available], ['Published offers', stats.published],
            ['NPC assignments retained', stats.assignedNPC], ['Player assignments retained', stats.assignedPlayer],
            ['Pending assignments', stats.pending], ['Archived offers', stats.archiveCount],
            ['Scheduled events', stats.scheduleSize], ['Supply exposure', stats.supplyExposure],
            ['Demand coverage', ratio(stats.demandAllocationCoverage)],
            ['Offer generation / hour', hours > 0 ? (stats.counts.Generated ?? 0) / hours : null],
            ['Expiry rate', ratio(stats.expiryRate)], ['Withdrawal rate', ratio(stats.withdrawalRate)],
            ['Time with no offers', elapsed(stats.starvationSeconds)],
            ['Average offer lifetime', elapsed(stats.averageOfferLifetimeSeconds)],
            ['Mean query time', ms(stats.queryTiming)], ['Mean event time', ms(stats.eventTiming)]
        ]),
        node('h3', 'Rejections by reason'),
        Object.keys(stats.rejections).length ? summary(Object.entries(stats.rejections)) : node('p', 'No publication rejections.', 'muted'),
        node('h3', 'Event counts'),
        Object.keys(stats.counts).length ? summary(Object.entries(stats.counts)) : node('p', 'No market events yet.', 'muted')
    );
}

function renderInjection() {
    if (mode !== 'fixture') return;
    const { authority, market } = session;
    const eventType = $('event-type').value;
    const demandEvent = eventType.startsWith('demand-');
    const inventoryEvent = eventType.startsWith('inventory-');
    const routeEvent = eventType.startsWith('route-');
    const assignmentEvent = eventType === 'npc' || eventType === 'fail';
    const fields = {
        demand: demandEvent, cargo: demandEvent || inventoryEvent, origin: inventoryEvent || routeEvent,
        destination: routeEvent || demandEvent, quantity: demandEvent || inventoryEvent,
        multiplier: eventType === 'price', offer: assignmentEvent
    };
    for (const [id, visible] of Object.entries(fields)) {
        const label = $(`${id}-field`);
        label.hidden = !visible;
        label.querySelector('input, select').disabled = !visible;
    }
    if (demandEvent) {
        replaceOptions('event-demand', [['', 'New demand'], ...(authority.demandIds?.() ?? []).map(id => [id, id])]);
        const demand = authority.demand($('event-demand').value);
        const options = demand?.lines?.map(line => line.cargoId) ?? authority.cargoIds();
        replaceOptions('event-cargo', options.map(id => [id, named(id, key => authority.cargo(key))]), 'water');
        const fresh = !demand && eventType === 'demand-add';
        $('destination-field').hidden = !fresh;
        $('event-destination').disabled = !fresh;
        if (fresh) replaceOptions('event-destination', authority.nodeIds().map(id => [id, named(id, key => authority.node(key))]), 'mine');
    }
    if (routeEvent || inventoryEvent) {
        const options = authority.nodeIds().map(id => [id, named(id, key => authority.node(key))]);
        replaceOptions('event-origin', options, 'hub');
        if (routeEvent) replaceOptions('event-destination', options.filter(([id]) => id !== $('event-origin').value), 'mine');
        if (inventoryEvent) replaceOptions('event-cargo', authority.cargoIds().map(id => [id, named(id, key => authority.cargo(key))]), 'water');
    }
    if (assignmentEvent) {
        const offers = market.queryOffers({ limit: assignableOfferLimit, order: 'desc' }).items;
        const ids = new Set(offers.map(offer => offer.contractId));
        for (const offer of currentOffers) {
            if (offer.marketStatus === 'Available' && !ids.has(offer.contractId)) offers.push(offer);
        }
        replaceOptions('event-offer', offers.map(offer => [offer.contractId, offer.displayCode ?? offer.contractId]), selection);
    }
    $('inject').querySelector('button').disabled = (assignmentEvent && !$('event-offer').value)
        || (eventType === 'demand-reduce' && !$('event-demand').value);
}

function render() {
    $('world-time').textContent = elapsed(session.market.worldTime);
    renderMarket();
    renderEconomy();
    renderInspector();
    renderTimeline();
    renderDiagnostics();
    renderInjection();
}

function pause() {
    clearInterval(timer);
    timer = null;
    $('play').disabled = false;
    $('pause').disabled = true;
}

function run(action) {
    try { action(); }
    catch (error) {
        pause();
        setFeedback(error.message, true);
    }
}

function getSeed() {
    const input = $('seed');
    if (!input.reportValidity()) throw new RangeError('Choose a whole seed from 0 to 4,294,967,295.');
    return input.valueAsNumber;
}

function reset(snapshot = null) {
    pause();
    const scenario = snapshot?.scenario ?? $('scenario').value;
    const seed = snapshot?.seed ?? (mode === 'fixture' ? getSeed() : null);
    const next = mode === 'fixture'
        ? createFixture(scenario, { seed, snapshot: snapshot?.data ?? null })
        : connectedFactory({ snapshot: snapshot?.data ?? null });
    const nextSession = next?.market && next.authority ? next : null;
    if (!nextSession) throw new TypeError('The adapter must return a market and its authority port.');
    session = nextSession;
    if (mode === 'fixture') {
        $('scenario').value = scenario;
        $('seed').value = seed;
        activeSeed = seed;
    }
    selection = null;
    selectedEvent = null;
    offset = 0;
    demandRowsOpen = false;
    supplyRowsOpen = false;
    timelineOpen = false;
    render();
}

function refreshMode() {
    $('mode').value = mode;
    $('mode').querySelector('option[value="connected"]').disabled = !connectedFactory;
    const fixtures = mode === 'fixture';
    $('mode-note').textContent = fixtures ? 'Fixture Mode uses synthetic test data.' : 'Connected Mode uses the supplied economic authority.';
    $('scenario').disabled = !fixtures;
    $('seed').disabled = !fixtures;
    $('injection-panel').hidden = !fixtures;
    $('save').disabled = typeof session.save !== 'function';
    $('restore').disabled = typeof session.save !== 'function';
}

function advance(target) {
    if (target == null) {
        pause();
        setFeedback('No scheduled event.');
        return;
    }
    session.market.advanceTo(target);
    render();
}

function onClick(id, action) {
    $(id).addEventListener('click', () => run(action));
}

function injectTest() {
    const type = $('event-type').value;
    const demandId = $('event-demand').value;
    const cargoId = $('event-cargo').value;
    const originNodeId = $('event-origin').value;
    const destinationNodeId = $('event-destination').value;
    const quantity = $('event-quantity').valueAsNumber;
    const contractId = $('event-offer').value;
    let event;
    switch (type) {
        case 'demand-add':
            event = demandId ? { type: 'DemandUpdated', demandId, cargoId, delta: quantity }
                : { type: 'DemandCreated', demandId: `test-demand-${session.market.getMarketStatistics().marketVersion + 1}`,
                    cargoId, quantity, destinationNodeId };
            break;
        case 'demand-reduce':
            event = { type: 'DemandUpdated', demandId, cargoId, delta: -quantity };
            break;
        case 'inventory-add':
        case 'inventory-reduce':
            event = { type: 'InventoryChanged', nodeId: originNodeId, cargoId, delta: type === 'inventory-add' ? quantity : -quantity };
            break;
        case 'route-close':
        case 'route-open':
            event = { type: 'RouteAvailabilityChanged', originNodeId, destinationNodeId, available: type === 'route-open' };
            break;
        case 'price':
            event = { type: 'MarketPriceChanged', multiplier: $('event-multiplier').valueAsNumber };
            break;
        case 'fail':
            event = { type: 'AssignmentFailure', stage: 'commit' };
            break;
    }
    pause();
    if (type === 'fail') {
        const offer = session.market.getOffer(contractId);
        const valid = offer && session.market.validateAssignment({
            contractId, carrierId: 'fixture-test', carrierType: 'NPC', idempotencyKey: 'fixture-validation',
            expectedContractVersion: offer.contractVersion, expectedQuoteVersion: offer.quoteVersion
        });
        if (!valid?.success) {
            setFeedback(`Test assignment cannot start · ${valid?.reason ?? 'Unavailable'}`, true);
            return;
        }
    }
    if (event) session.inject({ ...event, manualTest: true });
    if (type === 'npc' || type === 'fail') {
        selection = contractId;
        const result = session.assignNPC(contractId);
        setFeedback(result.success ? 'Test assignment committed.' : `Test assignment rejected · ${result.reason}`, !result.success);
    } else {
        setFeedback(`Test event applied · ${event.type}`);
    }
    render();
}

replaceOptions('scenario', Array.from(fixtureNames, name => [name, scenarioLabels[name] ?? name]));
reset();
refreshMode();

$('scenario').addEventListener('change', () => run(() => { reset(); setFeedback(); }));
$('mode').addEventListener('change', () => run(() => {
    const previous = mode;
    mode = $('mode').value;
    try { reset(); }
    catch (error) { mode = previous; refreshMode(); throw error; }
    refreshMode();
    setFeedback();
}));
$('offer-status').addEventListener('change', () => run(() => { offset = 0; render(); }));
for (const id of ['event-type', 'event-demand', 'event-origin']) $(id).addEventListener('change', renderInjection);
$('inject').addEventListener('submit', event => { event.preventDefault(); run(injectTest); });

onClick('reset', () => { reset(); setFeedback('Session reset.'); });
onClick('play', () => {
    if (timer !== null) return;
    setFeedback();
    $('play').disabled = true;
    $('pause').disabled = false;
    timer = setInterval(() => run(() => advance(session.market.worldTime + 300)), 600);
});
onClick('pause', pause);
onClick('step', () => { pause(); advance(session.market.nextEventTime()); });
onClick('previous', () => { offset = Math.max(0, offset - pageSize); render(); });
onClick('next', () => { offset += pageSize; render(); });
onClick('demand-limit', () => { demandRowsOpen = !demandRowsOpen; renderEconomy(); });
onClick('inventory-limit', () => { supplyRowsOpen = !supplyRowsOpen; renderEconomy(); });
onClick('timeline-limit', () => { timelineOpen = !timelineOpen; renderTimeline(); });
for (const button of document.querySelectorAll('[data-advance]')) {
    button.addEventListener('click', () => run(() => {
        pause();
        advance(session.market.worldTime + Number(button.dataset.advance));
    }));
}
onClick('save', () => {
    savedSnapshot = {
        mode, scenario: session.name ?? $('scenario').value, seed: mode === 'fixture' ? activeSeed : null,
        data: session.save()
    };
    try { localStorage.setItem(snapshotKey, JSON.stringify(savedSnapshot)); }
    catch { setFeedback('Snapshot saved for this tab. Browser storage is unavailable or full.'); return; }
    setFeedback(`Snapshot saved at ${elapsed(session.market.worldTime)}.`);
});
onClick('restore', () => {
    const snapshot = savedSnapshot ?? JSON.parse(localStorage.getItem(snapshotKey) ?? 'null');
    if (!snapshot) { setFeedback('No saved snapshot.'); return; }
    if (snapshot.mode !== mode) throw new Error('Switch to the data source that saved this snapshot.');
    reset(snapshot);
    setFeedback(`Snapshot restored to ${elapsed(session.market.worldTime)}.`);
});

// Host-supplied synchronous factory backed by its economic authority and market core.
export function registerConnectedSource(factory) {
    if (typeof factory !== 'function') throw new TypeError('Connected source must be a session factory.');
    connectedFactory = factory;
    refreshMode();
}

export function refreshConnectedSource() {
    if (mode !== 'connected') return false;
    render();
    return true;
}

if (typeof globalThis.createConnectedMarketSession === 'function') {
    registerConnectedSource(globalThis.createConnectedMarketSession);
}
