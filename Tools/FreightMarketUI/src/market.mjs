const number = value => typeof value === 'number' && Number.isFinite(value);
const rows = value => Array.isArray(value) ? value : [];
const terminal = new Set(['expired', 'withdrawn', 'assigned', 'cancelled']);
export const available = (item, time) => item?.status === 'available' && (!number(item.expiresAt) || item.expiresAt > time);
export const age = (item, time) => number(item.expiresAt) ? Math.max(0, item.expiresAt - time) : null;

export function readSnapshot(input, mode = 'snapshot') {
    if (!input || input.schemaVersion !== 1 || !Array.isArray(input.offers))
        throw new Error('snapshotInvalid');
    const facilities = Object.create(null);
    for (const node of rows(input.facilities ?? input.nodes)) if (node?.id) facilities[node.id] = node;
    const offers = {};
    for (const item of input.offers) {
        if (!item || typeof item.id !== 'string' || !item.id || Object.hasOwn(offers, item.id)) throw new Error('snapshotInvalid');
        const status = item.status === 'available' || terminal.has(item.status) ? item.status : 'unknown';
        const eligibility = ['compatible', 'warning', 'incompatible'].includes(item.eligibility) ? item.eligibility : 'unknown';
        Object.defineProperty(offers, item.id, { value: { ...item, status, eligibility, modes: rows(item.modes),
            tags: rows(item.tags), blocking: rows(item.blocking), warnings: rows(item.warnings), unknown: rows(item.unknown), equipment: rows(item.equipment),
            licenses: rows(item.licenses), difficultyFactors: rows(item.difficultyFactors), marketCategories: rows(item.marketCategories) }, enumerable: true });
    }
    const market = { mode, facilities, offers: { ...offers }, revision: number(input.revision) ? input.revision : 0,
        eventSequence: number(input.eventSequence) ? input.eventSequence : 0, events: rows(input.events).filter(event => event && typeof event.type === 'string').slice(-128),
        currentFacility: input.currentFacility ?? null, vehicle: input.vehicle ?? null, player: input.player,
        vesselPosition: input.vesselPosition, plannedRoute: rows(input.plannedRoute),
        worldTime: number(input.worldTime) ? input.worldTime : 0, connection: mode, caption: input.caption };
    return expire(market);
}

export function importSnapshot(input, previous) {
    const next = readSnapshot(input);
    if (previous?.mode !== 'snapshot') return next;
    for (const old of Object.values(previous.offers)) {
        const exists = Object.hasOwn(next.offers, old.id);
        const event = next.events.findLast(e => e.id === old.id && terminal.has(e.type));
        if (!exists) Object.defineProperty(next.offers, old.id, { enumerable: true, writable: true, configurable: true,
            value: { ...old, status: event?.type ?? (available(old, next.worldTime) ? 'withdrawn' : 'expired'),
                reason: event?.reason ?? 'missingFromSnapshot' } });
        else if (old.quoteVersion !== next.offers[old.id].quoteVersion || old.contractVersion !== next.offers[old.id].contractVersion ||
            old.rewardCents !== next.offers[old.id].rewardCents) next.offers[old.id] = { ...next.offers[old.id], revised: true };
    }
    return next;
}

export function expire(market) {
    const offers = { ...market.offers };
    let changed = false;
    for (const item of Object.values(offers)) {
        if (item.status !== 'available' || available(item, market.worldTime)) continue;
        changed = true;
        offers[item.id] = { ...item, status: 'expired', reason: 'offerWindowClosed' };
    }
    return changed ? { ...market, offers } : market;
}

export function applyEvent(market, event) {
    if (!event || !number(event.sequence) || event.sequence <= market.eventSequence) return market;
    const next = { ...market, offers: { ...market.offers }, eventSequence: event.sequence,
        worldTime: Math.max(market.worldTime, number(event.time) ? event.time : 0),
        revision: Math.max(market.revision, event.revision ?? market.revision),
        events: [...market.events, event].slice(-128) };
    const prior = Object.hasOwn(next.offers, event.id) ? next.offers[event.id] : null;
    if (event.type === 'disconnected') next.connection = 'disconnected';
    else if (event.type === 'restored') next.connection = next.mode;
    else if (event.type === 'published' && !prior && event.offer?.id === event.id)
        next.offers = { ...next.offers, ...readSnapshot({schemaVersion: 1, offers: [{...event.offer, status: 'available'}]}).offers };
    else if (event.type === 'revised' && prior && available(prior, next.worldTime) &&
        (event.offer?.quoteVersion > (prior.quoteVersion ?? 0) || event.offer?.contractVersion > (prior.contractVersion ?? 0)))
        next.offers[event.id] = readSnapshot({schemaVersion: 1, offers: [{
            ...prior, ...event.offer, id: prior.id, status: 'available', revised: true
        }]}).offers[event.id];
    else if (terminal.has(event.type) && prior) next.offers[event.id] = { ...prior, status: event.type, reason: event.reason };
    return expire(next);
}

export function getOffer(market, id) { return market && Object.hasOwn(market.offers, id) ? market.offers[id] : null; }

export const rangeFields = { distance: 'distanceKm', mass: 'massKg', volume: 'volumeM3',
    reward: 'rewardCents', net: 'netCents', duration: 'durationMinutes', remaining: 'remaining' };
export const selectFields = ['planet', 'region', 'origin', 'destination', 'category', 'tier', 'size',
    'service', 'difficulty', 'mode', 'eligibility', 'tag', 'equipment', 'license', 'returnLoad'];
export function offerField(item, key, market) {
    if (key === 'rate') return number(item.netCents) && item.durationMinutes > 0 ? item.netCents * 60 / item.durationMinutes : null;
    if (key === 'remaining') return age(item, market.worldTime);
    if (key === 'planet' || key === 'region') return market.facilities[item.origin]?.[key];
    if (key === 'mode') return item.modes;
    if (key === 'tag') return item.tags;
    if (key === 'license') return item.licenses;
    if (key === 'returnLoad') return Boolean(item.returnOrigin || item.returnLoad);
    return item[key];
}

export function queryOffers(market, {scope = 'regional', filters = {}, sort = 'remaining', order = 'asc', page = 1, pageSize = 12} = {}) {
    const here = market.facilities[market.currentFacility];
    const search = (filters.search ?? '').trim().toLowerCase();
    const matches = [];
    let scoped = 0;
    for (const item of Object.values(market.offers)) {
        if (!available(item, market.worldTime)) continue;
        const origin = market.facilities[item.origin];
        if (scope === 'local' && item.origin !== market.currentFacility) continue;
        if (scope === 'regional' && (!here || origin?.region !== here.region || origin?.planet !== here.planet)) continue;
        ++scoped;
        if (search && ![item.id, item.displayCode, item.cargoId, item.cargoName, item.cargoZh, item.origin,
            item.destination, origin?.name, market.facilities[item.destination]?.name, item.service].join(' ').toLowerCase().includes(search)) continue;
        if (filters.eligible && !['compatible', 'warning'].includes(item.eligibility)) continue;
        if (selectFields.some(key => {
            if (filters[key] === undefined || filters[key] === '') return false;
            const value = offerField(item, key, market);
            return Array.isArray(value) ? !value.includes(filters[key]) : String(value) !== String(filters[key]);
        })) continue;
        if (Object.entries(rangeFields).some(([filter, key]) => {
            const value = offerField(item, key, market);
            const lower = filters[filter + 'Min'];
            const upper = filters[filter + 'Max'];
            if (lower === undefined && upper === undefined) return false;
            const conversion = filter === 'reward' || filter === 'net' ? 100 : filter === 'remaining' ? 60 : 1;
            return !number(value) || lower !== undefined && value < lower * conversion || upper !== undefined && value > upper * conversion;
        })) continue;
        matches.push(item);
    }
    const compare = (a, b) => {
        const x = offerField(a, sort, market), y = offerField(b, sort, market);
        if (x == null || y == null) return x == null ? y == null ? 0 : 1 : -1;
        const delta = typeof x === 'number' && typeof y === 'number' ? x - y : String(x).localeCompare(String(y), 'en');
        return order === 'desc' ? -delta : delta;
    };
    matches.sort((a, b) => compare(a,b) || a.id.localeCompare(b.id,'en'));
    const pages = Math.max(1, Math.ceil(matches.length / pageSize));
    page = Math.max(1, Math.min(pages, page));
    return { rows: matches.slice((page-1)*pageSize, page*pageSize), scoped, count: matches.length, pages, page };
}

export function requestAssignment(market, request) {
    const item = getOffer(market, request?.id);
    if (market.connection === 'disconnected') return { outcome: 'disconnected' };
    if (!available(item, market.worldTime)) return { outcome: 'unavailable' };
    if (item.quoteVersion !== request.quoteVersion || item.contractVersion !== request.contractVersion) return { outcome: 'outdatedQuote' };
    if (item.eligibility === 'incompatible') return { outcome: 'incompatible' };
    if (market.mode !== 'fixture') return { outcome: 'previewOnly' };
    if (!['compatible', 'warning'].includes(item.eligibility)) return { outcome: 'eligibilityUnknown' };
    return { outcome: 'simulated', market: applyEvent(market, { sequence: market.eventSequence + 1,
        revision: market.revision + 1, id: item.id, type: 'assigned', reason: 'simulatedAssignment' }) };
}

export const preferencesKey = 'star-project-freight-ui-v1';
export const defaults = { scope: 'regional', filters: {}, sort: 'remaining', order: 'asc', selected: null, compare: [],
    columns: ['cargoName', 'origin', 'destination', 'service', 'massKg', 'distanceKm', 'durationMinutes', 'rewardCents',
        'netCents', 'remaining', 'eligibility'], widths: {}, language: 'en', left: 228, right: 342, mapHeight: 340,
    filtersHidden: false, inspectorHidden: false, reducedMotion: false, map: {zoom: 1, x: 0, y: 0, facilities: true, routes: true}};
export function loadPreferences(storage) {
    try {
        const cached = JSON.parse(storage.getItem(preferencesKey) ?? '{}');
        return { ...structuredClone(defaults), ...cached, map: { ...defaults.map, ...cached.map } };
    } catch { return structuredClone(defaults); }
}
export function savePreferences(storage, settings) {
    try { storage.setItem(preferencesKey, JSON.stringify(settings)); } catch {}
}
