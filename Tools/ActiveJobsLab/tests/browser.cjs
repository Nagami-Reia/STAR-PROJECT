const assert = require('node:assert/strict');
const { chromium } = require(process.env.PLAYWRIGHT_MODULE || 'playwright');

async function run() {
    const browser = await chromium.launch({
        executablePath: process.env.CHROMIUM_BIN || undefined, args: ['--no-sandbox']
    });
    try {
        const page = await browser.newPage({ viewport: { width: 1440, height: 900 } });
        const errors = [];
        page.on('pageerror', error => errors.push(error.message));
        await page.goto(process.env.ACTIVE_JOBS_LAB_URL || 'http://127.0.0.1:8771');
        const outcome = text => page.getByRole('status').getByText(text, { exact: true }).waitFor();
        const click = name => page.getByRole('button', { name, exact: true }).click();
        const scenario = async code => {
            await page.getByLabel('Scenario', { exact: true }).selectOption(code);
            await outcome('Fixture loaded');
        };
        const state = () => page.evaluate(() => fetch('/state').then(response => response.json()));
        await outcome('Ready');
        await scenario('D');
        await page.getByText('Plan conflict', { exact: true }).waitFor();
        const original = await state();
        assert.equal(original.capacity.kg, 0);
        await click('Optimize draft stops');
        await page.getByRole('status').getByText(/Plan optimized/).waitFor();
        await page.getByText('Feasible plan', { exact: true }).waitFor();
        const optimized = await state();
        assert.deepEqual(original.jobs, optimized.jobs);
        assert.equal(optimized.capacity.kg, 0);
        if (process.argv[2]) await page.screenshot({ path: process.argv[2], fullPage: true });

        await scenario('H');
        await click('Simulate pickup');
        await outcome('Pickup recorded');
        await click('Replay last cargo evidence');
        await outcome('Duplicate evidence ignored');
        assert.equal((await state()).jobs[0].aboard, 2);
        await click('Save snapshot');
        await outcome('Fixture snapshot saved in this browser.');
        await click('Cancel selected job');
        await outcome('Cancellation recorded');
        assert.equal((await state()).jobs[0].aboard, 2);
        await click('Restore saved snapshot');
        await outcome('Fixture snapshot restored');
        await page.getByLabel('Simulation facility').selectOption('1');
        await click('Simulate arrival');
        await outcome('Arrival recorded');
        await page.getByLabel('Cargo units').fill('1');
        await click('Simulate delivery');
        await outcome('Delivery recorded');
        const partiallyDelivered = await state();
        assert.equal(partiallyDelivered.jobs[0].delivered, 1);
        assert.equal(partiallyDelivered.jobs[0].aboard, 1);
        await click('Revise market quote');
        await outcome('Market quote revised');
        const revised = await state();
        assert.equal(revised.marketQuote, 3);
        assert.deepEqual(revised.jobs, partiallyDelivered.jobs);

        await scenario('J');
        await click('Simulate arrival');
        await outcome('Arrival blocked');
        await click('Restore route');
        await outcome('Route restored');
        assert.deepEqual(errors, []);
        console.log('Active Jobs Lab Chromium smoke passed.');
    } finally {
        await browser.close();
    }
}

run().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
