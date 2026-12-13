const assert = require('node:assert/strict');
const { chromium } = require(process.env.PLAYWRIGHT_MODULE || 'playwright');

async function run() {
    const browser = await chromium.launch({
        executablePath: process.env.CHROMIUM_BIN || undefined,
        args: ['--no-sandbox']
    });
    try {
        const page = await browser.newPage({ viewport: { width: 1440, height: 900 } });
        const errors = [];
        page.on('pageerror', error => errors.push(error.message));
        await page.goto(process.env.ACCEPTANCE_LAB_URL || 'http://127.0.0.1:8770');
        const outcome = text => page.getByRole('status').getByText(text, { exact: true }).waitFor();
        const click = name => page.getByRole('button', { name, exact: true }).click();
        await outcome('Ready');
        await click('Revise quote');
        await outcome('Quote Revised');
        await click('Accept previewed quote');
        await outcome('Version Conflict');
        await click('Preview current quote');
        await outcome('Previewed');
        await page.getByLabel('Injected failure').selectOption('Inventory');
        await click('Accept previewed quote');
        await outcome('Aborted');
        await page.getByText('Candidate Discarded', { exact: true }).waitFor();
        await page.getByLabel('Injected failure').selectOption('AfterCommit');
        await click('Accept previewed quote');
        await outcome('Response Lost');
        await click('Save snapshot');
        await outcome('Fixture snapshot saved in this browser.');
        await click('Cancel before pickup');
        await outcome('Cancelled Before Pickup');
        await click('Restore saved snapshot');
        await outcome('Snapshot Restored');
        await click('Repeat last request');
        await outcome('Receipt Replayed');
        await page.getByText('LAB-01/A', { exact: true }).waitFor();
        const screenshot = process.argv[2];
        if (screenshot) await page.screenshot({ path: screenshot, fullPage: true });
        await click('Reset fixture');
        await outcome('Fixture Reset');
        await page.getByLabel('Injected failure').selectOption('None');
        await click('Simulate NPC acceptance');
        await outcome('Committed');
        await click('Accept previewed quote');
        await outcome('Already Assigned');
        await page.getByLabel('Offer', { exact: true }).selectOption('3');
        await outcome('Previewed');
        await click('Toggle equipment');
        await outcome('Equipment Updated');
        await page.getByText('Missing Equipment', { exact: false }).waitFor();
        await click('Reset fixture');
        await outcome('Fixture Reset');
        const competing = await page.evaluate(async () => Promise.all(['accept', 'npc'].map(async command => {
            const response = await fetch('/action', {
                method: 'POST', headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ command, value: 'None' })
            });
            return (await response.json()).outcome;
        })));
        assert.deepEqual(competing.sort(), ['AlreadyAssigned', 'Committed']);
        assert.deepEqual(errors, []);
        console.log('Acceptance Lab Chromium smoke passed.');
    } finally {
        await browser.close();
    }
}

run().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
