import { preview } from './model.mjs';
import { sensitivity, simulate, strategies } from './simulation.mjs';
import { prepareNetwork } from './network.mjs';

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
        results = logs.map(({ file, data }) => {
            const definition = data.cargo ? { ...config.starter, cargo: data.cargo, units: data.units,
                difficulty: data.difficulty, service: data.service, insurance: data.insurance } : config.starter;
            return { file, data, estimate: preview(config, data, data, definition) };
        });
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

let experiments = [];
let networkDocument = null;
find('simulation-network').addEventListener('change', async event => {
    try {
        const file = event.target.files[0];
        networkDocument = null;
        if (!file) return;
        const candidate = JSON.parse(await file.text());
        const network = prepareNetwork(candidate);
        networkDocument = candidate;
        find('simulation-status').textContent = `${network.nodes.size} game facilities loaded.`;
    } catch (error) {
        find('simulation-status').textContent = error.message;
    }
});
const percent = value => (value * 100).toFixed(1) + '%';
const strategyNames = Object.keys(strategies);
function option(select, label, value = label) {
    select.add(Object.assign(document.createElement('option'), { value, textContent: label }));
}
option(find('simulation-strategy'), 'Compare all strategies', 'all');
for (const name of strategyNames) option(find('simulation-strategy'), name);

function draw(id, points, style) {
    const canvas = find(id);
    const ctx = canvas.getContext('2d');
    const { width, height } = canvas;
    const left = 50;
    const bottom = height - 23;
    const right = width - 18;
    const top = 14;
    ctx.clearRect(0, 0, width, height);
    if (!points.length) return;
    let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
    for (const [x, y] of points) {
        minX = Math.min(minX, x); maxX = Math.max(maxX, x);
        minY = Math.min(minY, y); maxY = Math.max(maxY, y);
    }
    const px = x => left + (x - minX) / (maxX - minX || 1) * (right - left);
    const py = y => bottom - (y - minY) / (maxY - minY || 1) * (bottom - top);
    ctx.strokeStyle = '#536571';
    ctx.fillStyle = '#ebf1f3';
    ctx.font = '12px system-ui';
    for (let i = 0; i <= 4; i++) {
        const y = top + (bottom - top) * i / 4;
        const x = left + (right - left) * i / 4;
        ctx.beginPath(); ctx.moveTo(left, y); ctx.lineTo(right, y); ctx.stroke();
        ctx.fillText(Math.round(maxY - (maxY - minY) * i / 4), 2, y + 4);
        ctx.fillText(Math.round(minX + (maxX - minX) * i / 4), x - 5, height - 5);
    }
    ctx.fillStyle = '#ffbb75';
    if (style === 'bars') {
        const interval = (right - left) / Math.max(1, points.length - 1);
        for (const [x, y] of points) ctx.fillRect(px(x) - interval * .3, py(y), interval * .6, bottom - py(y));
    } else for (const [x, y] of points) ctx.fillRect(px(x) - 1, py(y) - 1, 2, 2);
}

function showExperiment() {
    const item = experiments[Number(find('simulation-detail').value)];
    if (!item) return;
    const profits = item.contracts.map(row => row.profitCents / 100);
    const minimum = profits.reduce((v, p) => Math.min(v, p), Infinity);
    const maximum = profits.reduce((v, p) => Math.max(v, p), -Infinity);
    const range = (maximum - minimum) || 1;
    const histogram = Array.from({ length: 16 }, (_, i) => [minimum + (i + .5) * range / 16, 0]);
    for (const profit of profits) histogram[Math.min(15, Math.floor(16 * (profit - minimum) / range))][1]++;
    draw('profit-chart', profits.length ? histogram : [], 'bars');
    draw('reward-chart', item.contracts.filter((_, index) => index % Math.max(1, Math.ceil(profits.length / 3000)) === 0)
        .map(row => [row.minutes, row.rewardCents / 100]), 'dots');
    draw('balance-chart', item.balances.map(row => [row.order, row.balanceCents / 100]), 'dots');
    const wrap = find('income-by-group');
    wrap.replaceChildren();
    for (const [label, groups] of [['Tier', item.summary.incomeByTier], ['Difficulty', item.summary.incomeByDifficulty]]) {
        const list = document.createElement('ul');
        for (const [number, group] of Object.entries(groups))
            list.append(Object.assign(document.createElement('li'), {
                textContent: label + ' ' + number + ' · ' + cr(group.profitCents) + ' net across ' + group.contracts + ' attempts'
            }));
        wrap.append(list);
    }
}

find('simulation-detail').addEventListener('change', showExperiment);
find('simulate').addEventListener('click', () => {
    const status = find('simulation-status');
    try {
        const config = configuration();
        const seed = find('simulation-seed').valueAsNumber;
        const generated = find('simulation-count').valueAsNumber;
        const careers = Number(find('simulation-careers').value);
        const selected = find('simulation-strategy').value;
        const names = selected === 'all' ? strategyNames : [selected];
        experiments = names.map(strategy => simulate(config, { seed, generated, strategy, networkDocument, careers }));
        const selectors = find('simulation-detail');
        selectors.replaceChildren();
        const table = find('simulation-results');
        table.replaceChildren();
        for (const [index, item] of experiments.entries()) {
            option(selectors, item.strategy, String(index));
            const summary = item.summary;
            const row = table.insertRow();
            for (const value of [item.strategy, summary.attempted, percent(summary.completionRate), cr(summary.profitPerRealHourCents),
                percent(summary.bankruptcyProbability), percent(summary.meanUtilization), percent(summary.emptyReturnRate),
                percent(summary.meanSupply), percent(summary.meanDemand)]) row.insertCell().textContent = value;
        }
        find('simulation-comparison').hidden = false;
        find('simulation-plots').hidden = false;
        find('simulation-csv').disabled = false;
        find('simulation-json').disabled = false;
        status.textContent = generated.toLocaleString() + ' offers sampled per strategy across ' + careers + ' careers · ' +
            (networkDocument ? 'Exported game network' : 'Synthetic benchmark') + '.';
        showExperiment();
    } catch (error) {
        status.textContent = error.message;
    }
});

find('simulation-json').addEventListener('click', () => {
    download('freight-simulation.json', JSON.stringify(experiments), 'application/json');
});
find('simulation-csv').addEventListener('click', () => {
    const columns = ['strategy', 'career', 'order', 'cargo', 'tier', 'difficulty', 'service', 'minutes', 'realMinutes',
        'rewardCents', 'profitCents', 'delayCents', 'damageCents', 'share', 'unallocatedCents', 'completed', 'emptyReturn', 'utilization', 'supply', 'demand'];
    const escape = value => typeof value === 'string' ? '"' + value.replaceAll('"', '""') + '"' : String(value);
    const rows = experiments.flatMap(({ strategy, contracts }) =>
        contracts.map(record => columns.map(key => escape(key === 'strategy' ? strategy : record[key])).join(',')));
    download('freight-simulation.csv', [columns.join(','), ...rows].join('\n') + '\n', 'text/csv');
});

find('sensitivity-run').addEventListener('click', () => {
    const status = find('sensitivity-results');
    try {
        const strategy = find('simulation-strategy').value;
        const options = { strategy: strategy === 'all' ? 'Experienced' : strategy,
            seed: find('simulation-seed').valueAsNumber, generated: find('simulation-count').valueAsNumber,
            careers: Number(find('simulation-careers').value), networkDocument };
        status.textContent = sensitivity(configuration(), options, find('sensitivity').value)
            .map(row => `${Math.round(row.ratio * 100)}%: ${cr(row.summary.profitPerRealHourCents)}/h`).join(' · ');
    } catch (error) {
        status.textContent = error.message;
    }
});
