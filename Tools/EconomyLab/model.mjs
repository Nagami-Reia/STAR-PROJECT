const cents = credits => Math.round(100 * credits);

export function settlementCash(reward, delay, liability, allocated, prepaid) {
    return reward - delay - liability - (allocated - prepaid);
}

export function tripCost(rates, minutes, km, localJumps, interplanetaryJumps, vehicleRate = 0) {
    return rates.base + rates.time * minutes + rates.manualDistance * km +
        rates.localJump * localJumps + rates.interplanetaryJump * interplanetaryJumps + vehicleRate;
}

export function preview(config, route, telemetry = null, starter = config.starter) {
    const { pricing, cost, delay, ship } = config;
    const cargo = config.cargo.find(row => row.id === starter.cargo);
    const service = config.services.find(row => row.id === starter.service);
    const policy = config.insurance.find(row => row.id === starter.insurance);
    if (!cargo || !service || !policy) throw new Error('The starter cargo, service or insurance policy is missing.');
    if (cargo.requiredEquipment.some(item => !ship.equipment.includes(item)) ||
        cargo.requiredLicenses.some(item => !ship.licenses.includes(item)))
        throw new Error('The vessel supports ordinary cargo plus the configured equipment and licenses.');

    const mass = cargo.massKg * starter.units;
    const volume = cargo.volumeM3 * starter.units;
    const declared = cents(cargo.declaredValueCR * starter.units);
    if (!(mass > 0 && volume > 0) || mass / starter.units > ship.massKg || volume / starter.units > ship.volumeM3)
        throw new Error('The configured shipment exceeds vessel capacity or has invalid dimensions.');
    const billable = Math.max(mass, volume * pricing.volumeDensity);
    const pickupFeesCents = cents(cost.handling + starter.units * cost.package + (route.terminalFeesCR ?? (cost.hub + cost.ordinary))) +
        cents(declared / 100 * policy.rate) + cents(billable * cost.mass);

    const r = config.route;
    const manualKm = route.quantumEligible ? r.quantumManualKm : Math.max(route.physicalKm, r.minimumManualKm);
    const quantumMinutes = route.quantumEligible ? (r.localQuantumSeconds + route.calibrationSeconds) / 60 : 0;
    const flightMinutes = r.approachMinutes + manualKm / r.manualSpeedKmMinute + quantumMinutes;
    const referenceMinutes = flightMinutes + r.handlingMinutes;
    const referenceCostCents = cents(tripCost(cost, flightMinutes, manualKm, Number(route.quantumEligible), 0, ship.operatingCostCR ?? 0)) + pickupFeesCents;
    const earliestSeconds = service.id === 'Scheduled' ? referenceMinutes * 60 + r.windowWaitSeconds : 0;
    const allowedSeconds = service.id === 'Scheduled' ? earliestSeconds + r.windowDurationSeconds :
        referenceMinutes * 60 * service.deadline;
    const premium = cargo.tags.reduce((sum, tag) => sum + config.handlingPremium[tag], 0);
    const tier = config.tierMultiplier[cargo.tier - 1];
    const margin = referenceMinutes * pricing.labor * (1 + pricing.difficultyStep * (starter.difficulty - 1));
    const alternateMargin = pricing.alternateBaseMargin + pricing.alternateWeightRate * billable;
    const rewardCents = cents(referenceCostCents / 100 + margin * tier * service.multiplier * (route.marketMultiplier ?? 1) + premium);
    const alternateRewardCents = cents(referenceCostCents / 100 + alternateMargin * tier * service.multiplier * (route.marketMultiplier ?? 1) + premium);

    const result = { referenceMinutes, earliestSeconds, referenceCostCents, allowedSeconds, pickupFeesCents, rewardCents, alternateRewardCents };
    if (telemetry) {
        const late = telemetry.elapsedSeconds - allowedSeconds;
        const band = delay.seconds.findLastIndex(threshold => late > threshold);
        result.delayCents = band < 0 ? 0 : Math.round(rewardCents * delay.rates[band]);
        result.tripCostCents = telemetry.legs?.length && telemetry.legs.every(leg => Number.isFinite(leg.shareThrough)) ? telemetry.legs.reduce((sum, leg) => {
            const total = cents(tripCost(cost, leg.flightSeconds / 60, leg.manualKm, leg.localJumps, leg.interplanetaryJumps, ship.operatingCostCR ?? 0));
            return sum + Math.round(total * leg.shareThrough) - Math.round(total * leg.shareBefore);
        }, 0) : cents(tripCost(cost, telemetry.flightSeconds / 60, telemetry.manualKm,
            telemetry.localJumps, telemetry.interplanetaryJumps, ship.operatingCostCR ?? 0));
        result.profitCents = rewardCents - pickupFeesCents - result.tripCostCents - result.delayCents - (telemetry.damageCents ?? 0);
    }
    if (!Object.values(result).every(Number.isFinite) || !(referenceMinutes > 0 && allowedSeconds > 0 && rewardCents > 0))
        throw new Error('The route or pricing configuration contains invalid values.');
    return result;
}

export function difficulty(dimensions, settings) {
    const clamp = value => Math.max(0, Math.min(1, value));
    const weights = settings.weights.map(clamp);
    const total = weights.reduce((sum, value) => sum + value, 0);
    const score = total ? (100 * dimensions.reduce((sum, value, i) => sum + clamp(value) * weights[i], 0)) / total : 0;
    const boundaries = [];
    for (const boundary of settings.thresholds) boundaries.push(Math.max(boundaries.at(-1) ?? 0, Math.min(100, boundary)));
    return { score, tier: 1 + boundaries.filter(boundary => score > boundary).length };
}
