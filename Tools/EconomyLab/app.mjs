import { preview } from './model.mjs';

const find = id => document.getElementById(id);
const cr = value => (value / 100).toFixed(2) + ' CR';
const fixed = value => value.toFixed(2);
let logs = [];
let results = [];

function route() {
    return { physicalKm: find('distance').valueAsNumber, quantumEligible: find('quantum').checked, calibrationSeconds: 6 };
}

function configuration() {
    const text = find('config').value;
    if (!text.trim()) throw new Error('Load Config/LogisticsEconomy.json to start.');
    return JSON.parse(text);
}

function showError(error) {
    find('status').textContent = error.message;
}

function download(name, text, type) {
    const url = URL.createObjectURL(new Blob([text], { type }));
    const anchor = Object.assign(document.createElement('a'), { href: url, download: name });
    anchor.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function calculate() {
    results = [];
    find('quote').replaceChildren();
    find('flights').replaceChildren();
    find('comparison').hidden = true;
    try {
        const config = configuration();
        const reference = route();
        if (!(reference.physicalKm > 0)) throw new Error('Enter a positive route distance.');
        const quote = preview(config, reference);
        for (const [label, value] of [
            ['Reference time', fixed(quote.referenceMinutes) + ' min'],
            ['Delivery allowance', fixed(quote.allowedSeconds / 60) + ' min'],
            ['Estimated total cost', cr(quote.referenceCostCents)],
            ['Pickup fees', cr(quote.pickupFeesCents)],
            ['Reward · time-based model', cr(quote.rewardCents)],
            ['Reward · weight-based model', cr(quote.alternateRewardCents)],
            ['Estimated net · time-based model', cr(quote.rewardCents - quote.referenceCostCents)]
        ]) {
            for (const [tag, text] of [['dt', label], ['dd', value]]) {
                find('quote').append(Object.assign(document.createElement(tag), { textContent: text }));
            }
        }
        results = logs.map(({ file, data }) => ({ file, data, estimate: preview(config, data, data) }));
        for (const { file, data, estimate } of results) {
            const row = find('flights').insertRow();
            for (const value of [file, fixed(data.elapsedSeconds / 60), fixed(data.manualKm), cr(data.rewardCents),
                cr(estimate.rewardCents), cr(data.profitCents), cr(estimate.profitCents)]) row.insertCell().textContent = value;
        }
        find('comparison').hidden = results.length === 0;
        find('status').textContent = '';
    } catch (error) {
        showError(error);
    }
}

find('config-file').addEventListener('change', async event => {
    const file = event.target.files[0];
    if (!file) return;
    try {
        find('config').value = await file.text();
        calculate();
    } catch (error) { showError(error); }
});

find('telemetry').addEventListener('change', async event => {
    try {
        logs = await Promise.all([...event.target.files].map(async file => {
            const data = JSON.parse(await file.text());
            const fields = ['physicalKm', 'calibrationSeconds', 'elapsedSeconds', 'flightSeconds', 'manualKm',
                'localJumps', 'interplanetaryJumps', 'rewardCents', 'profitCents'];
            if (typeof data.quantumEligible !== 'boolean' || fields.some(field => !Number.isFinite(data[field])))
                throw new Error(file.name + ' is missing delivery telemetry fields.');
            return { file: file.name, data };
        }));
        find('records').textContent = logs.length ? logs.length + ' flight record(s) loaded.' : 'No flight records loaded.';
        calculate();
    } catch (error) { showError(error); }
});

find('calculate').addEventListener('click', calculate);
find('export').addEventListener('click', () => {
    try {
        const config = configuration();
        const reference = route();
        if (!(reference.physicalKm > 0)) throw new Error('Enter a positive route distance.');
        preview(config, reference);
        download('LogisticsEconomy.json', JSON.stringify(config, null, 2) + '\n', 'application/json');
    } catch (error) { showError(error); }
});
find('export-results').addEventListener('click', () => {
    const columns = 'file,elapsed_seconds,flight_seconds,manual_km,local_jumps,interplanetary_jumps,recorded_reward_cents,repriced_reward_cents,recorded_profit_cents,repriced_profit_cents';
    const rows = results.map(({ file, data, estimate }) => [
        '"' + (/^[=+\-@\t\r\n]/.test(file) ? "'" : '') + file.replaceAll('"', '""') + '"',
        data.elapsedSeconds, data.flightSeconds, data.manualKm, data.localJumps, data.interplanetaryJumps,
        data.rewardCents, estimate.rewardCents, data.profitCents, estimate.profitCents
    ].join(','));
    download('aster-flight-comparison.csv', [columns, ...rows].join('\n') + '\n', 'text/csv');
});

fetch('../../Config/LogisticsEconomy.json').then(response => {
    if (!response.ok) throw new Error('Load Config/LogisticsEconomy.json to start.');
    return response.text();
}).then(text => {
    if (find('config').value) return;
    find('config').value = text;
    calculate();
}).catch(() => {
    if (!find('config').value) find('status').textContent = 'Load Config/LogisticsEconomy.json to start.';
});
