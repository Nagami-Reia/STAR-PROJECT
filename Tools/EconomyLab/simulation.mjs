import { difficulty, preview, tripCost } from './model.mjs';
import { orderStops, prepareNetwork } from './network.mjs';

export const strategies = Object.freeze({
    Beginner:              { speed: .65, capacity: .52, risk: .14, batch: false, returnRate: .52 },
    Conservative:          { speed: .83, capacity: .70, risk: .03, batch: false, returnRate: .46 },
    Experienced:           { speed: 1.12, capacity: .80, risk: .07, batch: false, returnRate: .35 },
    'Profit Maximizer':    { speed: 1.20, capacity: .94, risk: .17, batch: true, returnRate: .28 },
    'Batch Delivery':      { speed: .94, capacity: 1.0, risk: .09, batch: true, returnRate: .16 },
    'Exploration-Oriented':{ speed: .85, capacity: .60, risk: .12, batch: false, returnRate: .38 },
    'Random Selection':    { speed: .90, capacity: .72, risk: .10, batch: false, returnRate: .50 }
});

function rng(seed) {
    let value = seed >>> 0;
    return () => {
        value = (Math.imul(value, 1664525) + 1013904223) >>> 0;
        return value / 2 ** 32;
    };
}

function pick(items, weight, random) {
    let target = random() * items.reduce((sum, item) => sum + weight(item), 0);
    for (const item of items) {
        target -= weight(item);
        if (target < 0) return item;
    }
    return items.at(-1);
}

function stats(rows, key) {
    const groups = {};
    for (const row of rows) {
        const value = row[key];
        const group = groups[value] ??= { contracts: 0, profitCents: 0 };
        group.contracts++;
        group.profitCents += row.profitCents;
    }
    return groups;
}

export function simulate(config, { seed = config.market.seed, generated = 10000, strategy = 'Experienced', networkDocument = null, careers = 20 } = {}) {
    if (!Number.isInteger(generated) || generated < 10000 || generated > 100000 || !Number.isInteger(seed))
        throw new Error('Use an integer seed and 10,000–100,000 generated contracts.');
    if (!Number.isInteger(careers) || careers < 1 || careers > Math.min(1000, generated)) throw new Error('Use 1–1,000 careers.');
    const network = networkDocument ? prepareNetwork(networkDocument) : null;
    const behavior = strategies[strategy];
    if (!behavior) throw new Error('Select a valid strategy.');
    const random = rng(seed);
    const ship = { ...config.ship, equipment: [...config.ship.equipment], licenses: [...config.ship.licenses] };
    const game = { ...config, ship };
    const beginning = Math.round(config.startingBalanceCR * 100);
    const returns = [];
    const snapshots = [];
    let bankruptcyCount = 0;
    let generatedCount = 0;

    // Independent careers give an empirical failure rate instead of counting
    // negative-balance frames in one long run. Each career starts at dispatch.
    for (let career = 0; career < careers; career++) {
        ship.massKg = config.ship.massKg;
        ship.volumeM3 = config.ship.volumeM3;
        ship.equipment = [...config.ship.equipment];
        ship.licenses = [...config.ship.licenses];
        let balance = beginning;
        let failed = false;
        let ownedUpgrade = false;
        let position = network?.start;
        const quota = Math.floor(generated * (career + 1) / careers) - Math.floor(generated * career / careers);
        for (let n = 0; n < quota;) {
            const marketSupply = .25 + .75 * random();
            const marketDemand = .35 + .65 * random();
            const options = [];
            const batchSize = Math.min(7, quota - n);
            const RouteChoices = network ? [...(network.outbound.get(position)?.values() ?? [])] : [];
            const eligible = config.cargo.filter(cargo => cargo.massKg <= ship.massKg && cargo.volumeM3 <= ship.volumeM3 &&
                cargo.requiredEquipment.every(value => ship.equipment.includes(value)) &&
                cargo.requiredLicenses.every(value => ship.licenses.includes(value)));
            if (!eligible.length) throw new Error('No cargo fits the simulated vessel and equipment.');
            const tierCounts = new Map(eligible.map(row => [row.tier, eligible.filter(other => other.tier === row.tier).length]));
            for (let j = 0; j < batchSize; j++, n++, generatedCount++) {
                const cargo = pick(eligible, row => config.tierWeight[row.tier - 1] / tierCounts.get(row.tier), random);
                const service = pick(config.services, row => row.weight, random);
                const cap = Math.min(config.market.maxUnits, Math.floor(ship.massKg / cargo.massKg), Math.floor(ship.volumeM3 / cargo.volumeM3));
                const units = 1 + Math.floor(random() * Math.max(1, cap));
                const edge = network ? RouteChoices[Math.floor(random() * RouteChoices.length)] : null;
                if (network && !edge) continue;
                const originNode = network?.nodes.get(position);
                const destinationNode = network?.nodes.get(edge?.destination);
                if (originNode?.productionCategories?.length && !originNode.productionCategories.includes(cargo.category)) continue;
                if (destinationNode?.consumptionCategories?.length && !destinationNode.consumptionCategories.includes(cargo.category)) continue;
                const physicalKm = edge?.physicalKm ?? (8 + random() * 650);
                const difficultyTier = network ? 1 : Math.min(5, 1 + Math.floor(physicalKm / 190 + .28 * (cargo.tier - 1)));
                const insurance = strategy === 'Conservative' ? 'Premium' : strategy === 'Profit Maximizer' ? 'Basic' : 'Standard';
                const definition = { cargo: cargo.id, units, difficulty: difficultyTier, service: service.id, insurance };
                const marketMultiplier = config.pricing.marketMin + (config.pricing.marketMax - config.pricing.marketMin) *
                    (.45 * marketDemand + .35 * (1 - marketSupply) + .2 * random());
                const route = { physicalKm, quantumEligible: edge?.quantumEligible ?? physicalKm >= 25,
                    calibrationSeconds: network?.document.calibrationSeconds ?? 6, marketMultiplier,
                    terminalFeesCR: network ? [originNode, destinationNode].reduce((sum, node) =>
                        sum + (node.type === 'Distribution' ? config.cost.hub : config.cost.ordinary), 0) : undefined };
                if (network) {
                    const initial = preview(game, route, null, definition);
                    const clamp = value => Math.max(0, Math.min(1, value));
                    const policy = config.insurance.find(row => row.id === insurance);
                    definition.difficulty = difficulty([
                        .45 * clamp(Math.max(originNode.terrainGrade ?? 0, destinationNode.terrainGrade ?? 0) / 5) +
                            .30 * clamp(1 - Math.min(originNode.approachMarginM ?? 5, destinationNode.approachMarginM ?? 5) / 5) +
                            .25 * clamp(edge.manualKm / 35),
                        clamp(initial.referenceMinutes * 60 / initial.allowedSeconds),
                        clamp((initial.pickupFeesCents + policy.capCR * 100) / Math.max(100, config.route.exposureScaleCR * 100)),
                        clamp(.2 + .12 * (cargo.requiredEquipment.length + cargo.requiredLicenses.length) +
                            (service.id === 'Scheduled' ? .25 : 0)),
                        .5 * clamp(Math.max(cargo.massKg * units / ship.massKg, cargo.volumeM3 * units / ship.volumeM3)) + .5 * cargo.fragility
                    ], config.difficulty).tier;
                }
                options.push({ cargo, route, edge, definition, quote: preview(game, route, null, definition) });
            }
            if (failed || !options.length) continue;
            const score = item => {
                if (strategy === 'Exploration-Oriented') return item.route.physicalKm;
                if (strategy === 'Conservative') return -item.definition.difficulty * 100000 + item.quote.rewardCents;
                if (strategy === 'Beginner') return -item.definition.difficulty * 100000 - item.quote.referenceMinutes;
                if (strategy === 'Random Selection') return 0;
                return (item.quote.rewardCents - item.quote.referenceCostCents) / item.quote.referenceMinutes;
            };
            if (strategy !== 'Random Selection') options.sort((a, b) => score(b) - score(a));
            const chosen = [];
            let mass = 0;
            let volume = 0;
            let fees = 0;
            let creditUsed = false;
            for (const item of options) {
                const nextMass = mass + item.cargo.massKg * item.definition.units;
                const nextVolume = volume + item.cargo.volumeM3 * item.definition.units;
                if (network && chosen.length && !orderStops(network, position, [...chosen, item].map(row => row.edge.destination)).length) continue;
                if (nextMass > ship.massKg * behavior.capacity || nextVolume > ship.volumeM3 * behavior.capacity) continue;
                if (fees + item.quote.pickupFeesCents > balance) {
                    if (!config.accounting?.recoveryCredit || creditUsed) continue;
                    creditUsed = true;
                }
                chosen.push(item);
                mass = nextMass; volume = nextVolume; fees += item.quote.pickupFeesCents;
                if (!behavior.batch || chosen.length === 3) break;
            }
            if (!chosen.length) {
                if (!config.accounting?.recoveryCredit && balance < Math.min(...options.map(item => item.quote.pickupFeesCents))) {
                    failed = true;
                    bankruptcyCount++;
                }
                continue;
            }

            // Model a shared departure followed by an incremental stop for
            // each additional destination. Allocate the sum once by loaded
            // chargeable weight with cumulative cent rounding.
            const main = chosen[0];
            const baseFlight = Math.max(.25, main.quote.referenceMinutes - config.route.handlingMinutes);
            const variation = (.75 + random() * .55) / behavior.speed;
            let operatingMinutes = baseFlight * variation + (chosen.length - 1) * 1.9;
            const localJumps = Number(main.route.quantumEligible);
            const manualKm = (localJumps ? config.route.quantumManualKm : main.route.physicalKm) * (1 + .25 * random()) +
                (chosen.length - 1) * 5;
            const wantsReturn = random() < behavior.returnRate;
            const waitingMinutes = (1 - marketSupply) * 2 + random() * 1.6;
            const weights = chosen.map(item => Math.max(item.cargo.massKg, item.cargo.volumeM3 * config.pricing.volumeDensity) * item.definition.units);
            const totalWeight = weights.reduce((sum, value) => sum + value, 0);
            const costs = new Array(chosen.length).fill(0);
            const arrival = new Array(chosen.length).fill(operatingMinutes);
            const runtimeCost = (minutes, km, jumps) => Math.round(100 * tripCost(config.cost, minutes, km,
                jumps, 0, ship.operatingCostCR ?? 0));
            const shareLeg = (indices, cost) => {
                const total = indices.reduce((sum, index) => sum + weights[index], 0);
                let weightThrough = 0;
                let centsThrough = 0;
                indices.forEach((index, i) => {
                    weightThrough += weights[index];
                    const stop = i === indices.length - 1 ? cost : Math.round(cost * weightThrough / total);
                    costs[index] += stop - centsThrough;
                    centsThrough = stop;
                });
            };
            const departure = position;
            if (network) {
                operatingMinutes = 0;
                const aboard = new Set(chosen.keys());
                for (const edge of orderStops(network, position, chosen.map(item => item.edge.destination))) {
                    const minutes = edge.travelSeconds / 60 * variation;
                    shareLeg([...aboard], runtimeCost(minutes, edge.manualKm, Number(edge.quantumEligible)));
                    operatingMinutes += minutes;
                    for (const index of aboard) {
                        if (chosen[index].edge.destination !== edge.destination) continue;
                        aboard.delete(index);
                        arrival[index] = operatingMinutes;
                    }
                    position = edge.destination;
                }
            } else shareLeg([...chosen.keys()], runtimeCost(operatingMinutes, manualKm, localJumps));
            const returnEdge = network && wantsReturn ? network.outbound.get(position)?.get(departure) : null;
            const emptyReturn = wantsReturn && (!network || !!returnEdge);
            const emptyMinutes = emptyReturn ? (returnEdge ? returnEdge.travelSeconds / 60 : baseFlight) / behavior.speed : 0;
            const emptyKm = returnEdge?.manualKm ?? (localJumps ? config.route.quantumManualKm : main.route.physicalKm);
            const emptyLegCents = emptyReturn ? runtimeCost(emptyMinutes, emptyKm, Number(returnEdge?.quantumEligible ?? main.route.quantumEligible)) : 0;
            if (returnEdge) position = departure;
            let tripNet = 0;
            for (let i = 0; i < chosen.length; i++) {
                const item = chosen[i];
                const { cargo, quote, definition } = item;
                const minutes = Math.max(quote.earliestSeconds / 60, arrival[i] + waitingMinutes +
                    config.route.handlingMinutes + i * .7 + (random() < behavior.risk ? 2 + random() * 11 : 0));
                const elapsedSeconds = minutes * 60;
                const late = elapsedSeconds - quote.allowedSeconds;
                const band = config.delay.seconds.findLastIndex(threshold => late > threshold);
                const delayCents = band < 0 ? 0 : Math.round(quote.rewardCents * config.delay.rates[band]);
                const policy = config.insurance.find(row => row.id === definition.insurance);
                const severity = random() < behavior.risk * (.35 + (cargo.fragility ?? .2)) ? random() * .8 : 0;
                const damageCents = Math.min(Math.round(policy.capCR * 100),
                    Math.round(cargo.declaredValueCR * 100 * definition.units * severity * policy.liability));
                const share = costs[i];
                const profitCents = quote.rewardCents - quote.pickupFeesCents - delayCents - damageCents - share;
                tripNet += profitCents;
                returns.push({ career, order: n, cargo: cargo.id, tier: cargo.tier, difficulty: definition.difficulty,
                    service: definition.service, origin: item.edge?.origin, destination: item.edge?.destination, minutes, realMinutes: (minutes + emptyMinutes) * weights[i] / totalWeight,
                    rewardCents: quote.rewardCents, profitCents, delayCents, damageCents, share,
                    unallocatedCents: i === 0 ? emptyLegCents : 0,
                    completed: delayCents < quote.rewardCents, emptyReturn, utilization: Math.max(mass / ship.massKg, volume / ship.volumeM3),
                    supply: marketSupply, demand: marketDemand });
            }
            balance += tripNet - emptyLegCents;
            if (!ownedUpgrade && balance >= beginning + 2 * config.pricesCR.ExpandedStorage * 100 &&
                ['Profit Maximizer', 'Batch Delivery', 'Experienced'].includes(strategy)) {
                balance -= config.pricesCR.ExpandedStorage * 100;
                ship.massKg *= 1.25;
                ship.volumeM3 *= 1.35;
                ownedUpgrade = true;
            }
            if (balance < 0 && !config.accounting?.recoveryCredit) { failed = true; bankruptcyCount++; }
            snapshots.push({ career, order: n, balanceCents: balance, ownedUpgrade });
        }
        if (!failed && balance < 0) bankruptcyCount++;
    }

    const careerRates = Array.from({ length: careers }, () => ({ cents: 0, minutes: 0 }));
    for (const row of returns) {
        const career = careerRates[row.career];
        career.cents += row.profitCents - row.unallocatedCents;
        career.minutes += row.realMinutes;
    }
    const rates = careerRates.map(row => row.minutes ? row.cents * 60 / row.minutes / 100 : 0).sort((a, b) => a - b);
    const mean = rates.reduce((sum, point) => sum + point, 0) / careers;
    const deviation = Math.sqrt(rates.reduce((sum, point) => sum + (point - mean) ** 2, 0) / Math.max(1, careers - 1));
    const quantile = p => {
        const index = p * (rates.length - 1);
        const low = Math.floor(index);
        return rates[low] + ((rates[low + 1] ?? rates[low]) - rates[low]) * (index - low);
    };
    const profit = returns.reduce((sum, row) => sum + row.profitCents - row.unallocatedCents, 0);
    const minutes = returns.reduce((sum, row) => sum + row.realMinutes, 0);
    const length = returns.length;
    const summary = {
        generated: generatedCount, attempted: length,
        distributionCRPerHour: { mean, standardDeviation: deviation, median: quantile(.5),
            p5: quantile(.05), p25: quantile(.25), p75: quantile(.75), p95: quantile(.95),
            approximateMean95: [mean - 1.96 * deviation / Math.sqrt(careers), mean + 1.96 * deviation / Math.sqrt(careers)] },
        completionRate: length ? returns.filter(row => row.completed).length / length : 0,
        bankruptcyProbability: bankruptcyCount / careers,
        profitPerRealHourCents: minutes ? Math.round(profit * 60 / minutes) : 0,
        meanUtilization: length ? returns.reduce((sum, row) => sum + row.utilization, 0) / length : 0,
        emptyReturnRate: length ? returns.filter(row => row.emptyReturn).length / length : 0,
        meanSupply: length ? returns.reduce((sum, row) => sum + row.supply, 0) / length : 0,
        meanDemand: length ? returns.reduce((sum, row) => sum + row.demand, 0) / length : 0,
        incomeByTier: stats(returns, 'tier'),
        incomeByDifficulty: stats(returns, 'difficulty')
    };
    return { seed, strategy, careers, source: network ? 'exported-network' : 'synthetic', summary, contracts: returns, balances: snapshots };
}

export function sensitivity(config, options, parameter, ratios = [.8, 1, 1.2]) {
    const profiles = {
        labor: ['pricing', 'labor'], quantum: ['cost', 'localJump'], timeCost: ['cost', 'time'],
        balance: ['', 'startingBalanceCR'], capacity: ['ship', 'massKg'], haulMultiplier: ['pricing', 'marketMax']
    };
    const path = profiles[parameter];
    if (!path) throw new Error('Unsupported sensitivity parameter.');
    return ratios.map(ratio => {
        const draft = structuredClone(config);
        const parent = path[0] ? draft[path[0]] : draft;
        parent[path[1]] *= ratio;
        return { parameter, ratio, value: parent[path[1]], summary: simulate(draft, options).summary };
    });
}
