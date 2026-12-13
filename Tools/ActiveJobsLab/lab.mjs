const $ = id => document.getElementById(id);
const esc = value => String(value ?? '—').replace(/[&<>"']/g, c => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
})[c]);
const pretty = value => String(value).replace(/([a-z])([A-Z])/g, '$1 $2').replace(/-/g, ' ');
const seconds = value => Number.isFinite(value) ? `${Math.round(value)} s` : '—';
const money = cents => (cents / 100).toLocaleString('en', { minimumFractionDigits: 2, maximumFractionDigits: 2 }) + ' CR';
const number = value => value.toLocaleString('en', { maximumFractionDigits: 2 });
const measure = (value, units) => Number.isFinite(value) ? `${number(value)} ${units}` : '—';
const panel = (key, heading, contents) => `<article class="${key}"><h2>${esc(heading)}</h2>${contents}</article>`;
const details = rows => '<dl>' + rows.map(([heading, value]) => `<dt>${esc(heading)}</dt><dd>${esc(value)}</dd>`).join('') + '</dl>';
const table = (headers, rows) => '<div class="table-wrap"><table><thead><tr>' + headers.map(label =>
    `<th scope="col">${esc(label)}</th>`).join('') + '</tr></thead><tbody>' + rows + '</tbody></table></div>';
const row = items => `<tr>${items.map(value => `<td>${esc(value)}</td>`).join('')}</tr>`;
const note = message => `<p class="note">${esc(message)}</p>`;
const snapshots = 'star-project-active-jobs-lab-v1';
let state;
let busy = false;

function registry(snapshot) {
    return table(['Job', 'Lifecycle', 'Route', 'Picked up', 'Delivered', 'Accepted quote', 'Next action'], snapshot.jobs.map((job, index) =>
        `<tr><td><button data-command="select" data-value="${index}" aria-pressed="${index===snapshot.selected}">${esc(job.id)}</button></td>
        <td>${esc(pretty(job.status))}</td><td>${esc(job.origin)} → ${esc(job.destination)}</td>
        <td>${job.aboard+job.delivered+job.returned} / ${job.units}</td><td>${job.delivered} / ${job.units}</td>
        <td>v${job.quote} · ${esc(money(job.rewardCents))}</td>
        <td>${esc(job.nextAction ? pretty(job.nextAction.type) : '—')}</td></tr>`).join(''));
}

function objectives(job) {
    const objectiveNames = new Map(job.objectives.map(objective => [objective.id, pretty(objective.type)]));
    return job.objectives.length ? table(['Objective', 'State', 'Progress', 'Dependencies', 'Evidence / reason'], job.objectives.map(objective =>
        `<tr data-phase="${esc(objective.status)}"><td>${esc(pretty(objective.type))}</td><td>${esc(objective.status)}</td>
        <td>${objective.completed} / ${objective.required}</td><td>${esc(objective.prerequisites.map(key => objectiveNames.get(key) ?? key).join(', ') || '—')}</td>
        <td>${esc(objective.reason || objective.evidence || '—')}</td></tr>`).join('')) : note('No objectives for this job.');
}

function planPanel(plan) {
    const summary = `<div class="summary"><strong class="${plan.feasible ? 'positive' : 'negative'}">
        ${plan.feasible ? plan.complete ? 'Feasible plan' : 'Incomplete plan' : 'Plan conflict'}</strong>
        <span>${measure(plan.distance, 'km')}</span><span>${measure(plan.loadedDistance, 'km loaded')}</span>
        <span>${measure(plan.emptyDistance, 'km empty')}</span><span>${money(plan.costCents)} estimate</span>
        <span>Finish at ${seconds(plan.completion)}</span></div>`;
    const problem = plan.issues.map(issue => `<p class="problem">${esc(pretty(issue.code))} · Stop ${issue.step} ${esc(issue.job)}</p>`).join('');
    const stops = !plan.stops.length ? note('No pending stops.') : table(['Order', 'Stop', 'Job', 'Arrival',
        'Leg distance', 'Projected load after stop', 'Leg cost', 'Reorder'], plan.stops.map((stop, index) =>
        `<tr><td>${index+1}</td><td>${esc(stop.type)} · ${esc(stop.node)}</td><td>${esc(stop.job)} × ${stop.units}</td>
        <td>${seconds(stop.arrival)}</td><td title="${esc(stop.reference ?? '')}">${measure(stop.distance, 'km')}</td>
        <td>${stop.kg == null ? '—' : `${measure(stop.kg,'kg')} / ${measure(stop.m3,'m³')}`}</td>
        <td>${stop.costCents == null ? '—' : money(stop.costCents)}</td><td class="controls-cell">
        <button data-command="up" data-value="${index}" data-unavailable="${index===0}" aria-label="Move stop ${index+1} up">↑</button>
        <button data-command="down" data-value="${index}" data-unavailable="${index===plan.stops.length-1}" aria-label="Move stop ${index+1} down">↓</button>
        </td></tr>`).join(''));
    return summary+stops+problem;
}

function deadlines(snapshot) {
    const stops = snapshot.plan.stops.filter(item => item.deadline>0).map(stop =>
        row([stop.job, seconds(stop.arrival), seconds(stop.deadline), seconds(stop.slack), stop.risk]));
    return stops.length ? table(['Job', 'ETA', 'Deadline', 'Slack', 'Risk'], stops.join('')) : note('No reachable delivery forecast.');
}

function render(next) {
    state = next;
    $('scenario').innerHTML = next.scenarios.map((value, index) => {
        const letter = String.fromCharCode(65 + index);
        return `<option value="${letter}">${letter} · ${esc(value)}</option>`;
    }).join('');
    $('scenario').value = next.scenario;
    const facility = $('facility').value;
    $('facility').innerHTML = next.facilities.map((value, index) => `<option value="${index}">${esc(value)}</option>`).join('');
    $('facility').value = facility || '0';
    $('outcome').textContent = next.outcome + (next.debug ? ` · ${next.debug}` : '');
    $('environment').textContent = `${next.facility} · World ${seconds(next.now)} · Market quote v${next.marketQuote}`;
    document.querySelector('[data-command=route]').textContent = next.routeAvailable ? 'Inject route failure' : 'Restore route';
    document.querySelector('[data-command=vehicle]').textContent = next.vehicleAvailable ? 'Inject vehicle failure' : 'Restore vehicle';
    const job=next.jobs[next.selected];
    const capacity = details([
        ['Actual aboard', `${measure(next.capacity.kg,'kg')} / ${measure(next.capacity.m3,'m³')}`],
        ['Vehicle limit', `${measure(next.capacity.maxKg,'kg')} / ${measure(next.capacity.maxM3,'m³')}`],
        ['Projected peak', number(100*next.plan.peak) + '%'],
        ['Waiting / delivered / returned', `${job.waiting} / ${job.delivered} / ${job.returned}`],
        ['Route / vehicle', `${next.routeAvailable ? 'Available' : 'Interrupted'} / ${next.vehicleAvailable ? 'Available' : 'Interrupted'}`],
    ]);
    const timeline = next.events.length ? table(['Event', 'World time', 'Job', 'Evidence'], next.events.slice().reverse().map(event =>
        row([event.id, seconds(event.time), event.job || '—', pretty(event.action)])).join('')) : note('Awaiting a fixture event.');
    $('inspectors').innerHTML = panel('registry', 'Job registry', registry(next))
        +panel('capacity', 'Capacity profile', capacity)
        +panel('plan', 'Operational plan', planPanel(next.plan))
        +panel('deadlines', 'Deadline monitor', deadlines(next))
        +panel('objectives', `Objective graph · ${job.id}`, objectives(job))
        +panel('events', 'Event timeline', timeline);
}

function controls() {
    document.querySelectorAll('button, select').forEach(element => {
        element.disabled = busy || !state || element.dataset.unavailable === 'true';
    });
    document.querySelector('[data-local=restore]').disabled = busy || !state || !localStorage.getItem(snapshots);
}

async function request(command, value = '') {
    if (busy) return;
    busy = true;
    controls();
    try {
        const response = await (command ? fetch('/action', {
            method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ command, value })
        }) : fetch('/state'));
        const payload = await response.json();
        if (!response.ok) throw new Error(payload.error);
        render(payload);
    } catch (error) {
        $('outcome').textContent = 'Lab unavailable. ' + error.message;
    } finally {
        busy = false;
        controls();
    }
}

$('scenario').addEventListener('change', event => request('scenario', event.target.value));
document.addEventListener('click', event => {
    const button = event.target.closest('button');
    if (!button || !state) return;
    const command = button.dataset.command;
    if (button.dataset.local === 'save') {
        localStorage.setItem(snapshots, state.snapshot);
        $('outcome').textContent = 'Fixture snapshot saved in this browser.';
        controls();
    } else if (button.dataset.local === 'restore') {
        request('restore', localStorage.getItem(snapshots));
    } else if (command === 'arrive') {
        request(command, $('facility').value);
    } else if (['pickup','deliver','return'].includes(command)) {
        request(command, $('units').value);
    } else if (command) {
        request(command, button.dataset.value);
    }
});
request();
