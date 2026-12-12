import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { simulate, strategies } from './simulation.mjs';

const config = JSON.parse(readFileSync(new URL('../../Config/LogisticsEconomy.json', import.meta.url), 'utf8'));
const seed = 84127;
const generated = 10000;
const results = Object.keys(strategies).map(strategy => simulate(config, { seed, generated, strategy }));
for (const result of results) {
    const { summary, contracts, balances } = result;
    assert.equal(summary.generated, generated);
    assert.ok(summary.attempted > 0);
    assert.ok(summary.completionRate >= 0 && summary.completionRate <= 1);
    assert.ok(summary.bankruptcyProbability >= 0 && summary.bankruptcyProbability <= 1);
    assert.ok(contracts.every(row => Number.isSafeInteger(row.profitCents) && row.utilization <= 1.000001));
    assert.ok(balances.every(row => Number.isSafeInteger(row.balanceCents)));
    for (const groups of [summary.incomeByTier, summary.incomeByDifficulty])
        assert.equal(Object.values(groups).reduce((sum, group) => sum + group.contracts, 0), summary.attempted);
}
const batch = results.find(item => item.strategy === 'Batch Delivery');
assert.deepEqual(batch, simulate(config, { seed, generated, strategy: 'Batch Delivery' }));
assert.notDeepEqual(batch.summary, simulate(config, { seed: seed + 1, generated, strategy: 'Batch Delivery' }).summary);
const broke = simulate({ ...config, accounting: { ...config.accounting, recoveryCredit: false }, startingBalanceCR: 0 }, { seed, generated, strategy: 'Conservative' });
assert.equal(broke.summary.generated, generated);
assert.equal(broke.summary.bankruptcyProbability, 1);
assert.equal(broke.summary.attempted, 0);
const recovery = simulate({ ...config, startingBalanceCR: 0 }, { seed, generated, strategy: 'Conservative' });
assert.ok(recovery.summary.attempted > 0);
assert.ok(batch.contracts.some(row => row.unallocatedCents > 0));
assert.ok(batch.contracts.every(row => row.emptyReturn || row.unallocatedCents === 0));
assert.throws(() => simulate(config, { generated: 9999 }), /10,000/);
console.log('Verified 70,000 offers across seven strategies, seed replay, seed sensitivity and a zero-balance control.');

if (process.argv.includes('--report')) {
    console.log('| Strategy | Generated | Attempted | Completed | CR / simulated real hour | Insolvency | Utilization | Empty return |');
    console.log('| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |');
    const pct = rate => (100 * rate).toFixed(1) + '%';
    for (const { strategy, summary: s } of results)
        console.log(`| ${strategy} | ${s.generated} | ${s.attempted} | ${pct(s.completionRate)} | ${(s.profitPerRealHourCents / 100).toFixed(2)} | ${pct(s.bankruptcyProbability)} | ${pct(s.meanUtilization)} | ${pct(s.emptyReturnRate)} |`);
}
