const cents = credits => Math.round(100 * credits);

function tripCost(rates, minutes, km, localJumps, interplanetaryJumps) {
    return rates.base + rates.time * minutes + rates.manualDistance * km +
        rates.localJump * localJumps + rates.interplanetaryJump * interplanetaryJumps;
}

export function preview(config, route, telemetry = null) {
    const { starter, pricing, cost, delay, ship } = config;
    const cargo = config.cargo.find(row => row.id === starter.cargo);
    const service = config.services.find(row => row.id === starter.service);
    const policy = config.insurance.find(row => row.id === starter.insurance);
    if (!cargo || !service || !policy) throw new Error('The starter cargo, service or insurance policy is missing.');
    if (cargo.requiredEquipment.length || cargo.requiredLicenses.length)
        throw new Error('The Aster vessel supports ordinary cargo in this slice.');

    const mass = cargo.massKg * starter.units;
    const volume = cargo.volumeM3 * starter.units;
    const declared = cents(cargo.declaredValueCR * starter.units);
    if (!(mass > 0 && volume > 0) || mass > ship.massKg || volume > ship.volumeM3)
        throw new Error('The configured shipment exceeds vessel capacity or has invalid dimensions.');
    const billable = Math.max(mass, volume * pricing.volumeDensity);
    const pickupFeesCents = cents(cost.handling + starter.units * cost.package + cost.hub + cost.ordinary) +
        cents(declared / 100 * policy.rate) + cents(billable * cost.mass);

    const r = config.route;
    const manualKm = route.quantumEligible ? r.quantumManualKm : Math.max(route.physicalKm, r.minimumManualKm);
    const quantumMinutes = route.quantumEligible ? (r.localQuantumSeconds + route.calibrationSeconds) / 60 : 0;
    const flightMinutes = r.approachMinutes + manualKm / r.manualSpeedKmMinute + quantumMinutes;
    const referenceMinutes = flightMinutes + r.handlingMinutes;
    const referenceCostCents = cents(tripCost(cost, flightMinutes, manualKm, Number(route.quantumEligible), 0)) + pickupFeesCents;
    const allowedSeconds = referenceMinutes * 60 * service.deadline;
    const premium = cargo.tags.reduce((sum, tag) => sum + config.handlingPremium[tag], 0);
    const tier = config.tierMultiplier[cargo.tier - 1];
    const margin = referenceMinutes * pricing.labor * (1 + pricing.difficultyStep * (starter.difficulty - 1));
    const alternateMargin = pricing.alternateBaseMargin + pricing.alternateWeightRate * billable;
    const rewardCents = cents(referenceCostCents / 100 + margin * tier * service.multiplier + premium);
    const alternateRewardCents = cents(referenceCostCents / 100 + alternateMargin * tier * service.multiplier + premium);

    const result = { referenceMinutes, referenceCostCents, allowedSeconds, pickupFeesCents, rewardCents, alternateRewardCents };
    if (telemetry) {
        const late = telemetry.elapsedSeconds - allowedSeconds;
        const band = delay.seconds.findLastIndex(threshold => late > threshold);
        result.delayCents = band < 0 ? 0 : Math.round(rewardCents * delay.rates[band]);
        result.tripCostCents = cents(tripCost(cost, telemetry.flightSeconds / 60, telemetry.manualKm,
            telemetry.localJumps, telemetry.interplanetaryJumps));
        result.profitCents = rewardCents - pickupFeesCents - result.tripCostCents - result.delayCents;
    }
    if (!Object.values(result).every(Number.isFinite) || !(referenceMinutes > 0 && allowedSeconds > 0 && rewardCents > 0))
        throw new Error('The route or pricing configuration contains invalid values.');
    return result;
}
