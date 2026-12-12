import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { preview } from './model.mjs';

const config = JSON.parse(readFileSync(new URL('../../Config/LogisticsEconomy.json', import.meta.url), 'utf8'));
assert.equal(config.cargo.length, 50);
assert.equal(new Set(config.cargo.map(item => item.id)).size, 50);
assert.equal(new Set(config.cargo.map(item => item.category)).size, 10);
const rows = [];
const expected = [];
const columns = ['referenceMinutes', 'referenceCostCents', 'allowedSeconds', 'pickupFeesCents', 'rewardCents',
    'alternateRewardCents', 'delayCents', 'tripCostCents', 'profitCents'];

function addScenario(cfg, physicalKm, quantumEligible, flightSeconds, manualKm, elapsedSeconds, localJumps, interplanetaryJumps) {
    const { starter, pricing, cost, delay, route } = cfg;
    const cargo = cfg.cargo.find(row => row.id === starter.cargo);
    const service = cfg.services.find(row => row.id === starter.service);
    const policy = cfg.insurance.find(row => row.id === starter.insurance);
    const observed = { physicalKm, quantumEligible, calibrationSeconds: 6, flightSeconds, manualKm,
        elapsedSeconds, localJumps, interplanetaryJumps };
    const result = preview(cfg, observed, observed);
    expected.push(columns.map(key => result[key]));
    rows.push([
        cost.base, cost.time, cost.manualDistance, cost.localJump, cost.interplanetaryJump, cost.mass,
        physicalKm, route.minimumManualKm, route.quantumManualKm, route.manualSpeedKmMinute,
        route.approachMinutes, route.handlingMinutes, route.localQuantumSeconds, 6, Number(quantumEligible),
        cargo.massKg * starter.units, cargo.volumeM3 * starter.units, pricing.volumeDensity,
        cost.handling + starter.units * cost.package + cost.hub + cost.ordinary,
        policy.rate, cargo.declaredValueCR * starter.units,
        cfg.tierMultiplier[cargo.tier - 1], service.multiplier, pricing.labor, pricing.difficultyStep,
        cargo.tags.reduce((sum, tag) => sum + cfg.handlingPremium[tag], 0), service.deadline, elapsedSeconds,
        pricing.alternateBaseMargin, pricing.alternateWeightRate, starter.difficulty,
        flightSeconds / 60, manualKm, localJumps, interplanetaryJumps, ...delay.seconds, ...delay.rates
    ].join(' '));
}

const sample = { physicalKm: 447, quantumEligible: true, calibrationSeconds: 6 };
const quote = preview(config, sample);
assert.equal(quote.referenceCostCents, 12020);
assert.equal(quote.rewardCents, 33793);
assert.equal(quote.pickupFeesCents, 3540);

for (const late of [-1, 0, .001, 60, 60.001, 180, 180.001, 600, 600.001]) {
    const observed = { ...sample, elapsedSeconds: quote.allowedSeconds + late, flightSeconds: 120, manualKm: 18,
        localJumps: 1, interplanetaryJumps: 0 };
    addScenario(config, sample.physicalKm, true, 120, 18, observed.elapsedSeconds, 1, 0);
    if (late === 0) assert.equal(preview(config, sample, observed).delayCents, 0);
    if (late > 600) assert.equal(preview(config, sample, observed).delayCents, quote.rewardCents);
}
addScenario(config, 12, false, 135, 14.5, 400, 0, 0);

for (const cargo of config.cargo.filter(item => !item.requiredEquipment.length && !item.requiredLicenses.length)) {
    const edited = structuredClone(config);
    edited.starter.cargo = cargo.id;
    edited.starter.units = 1;
    edited.starter.service = 'Priority';
    edited.pricing.volumeDensity = 450;
    edited.pricing.labor = 18.5;
    addScenario(edited, 447, true, 215.7, 42.137, 2000, 1, 1);
}
assert.throws(() => preview({ ...config, ship: { ...config.ship, massKg: 50 } }, sample), /capacity/);
assert.throws(() => preview({ ...config, starter: { ...config.starter, cargo: 'MED04' } }, sample), /ordinary cargo/);

const temp = mkdtempSync(join(tmpdir(), 'star-economy-'));
try {
    const executable = join(temp, process.platform === 'win32' ? 'model-golden.exe' : 'model-golden');
    const compile = spawnSync(process.env.CXX || 'c++', ['-std=c++17', '-Wall', '-Wextra', '-Werror',
        fileURLToPath(new URL('./model-golden.cpp', import.meta.url)), '-o', executable], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.error?.message || compile.stderr);
    const run = spawnSync(executable, { input: rows.join('\n') + '\n', encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr);
    const actual = run.stdout.trim().split('\n').map(line => line.split(/\s+/).map(Number));
    assert.deepEqual(actual, expected);
    console.log(`Matched C++ and Economy Lab across ${rows.length} scenarios.`);
} finally {
    rmSync(temp, { recursive: true, force: true });
}
