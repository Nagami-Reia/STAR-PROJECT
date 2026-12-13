const $ = id => document.getElementById(id);
const money = cents => (cents / 100).toLocaleString('en', { minimumFractionDigits: 2, maximumFractionDigits: 2 }) + ' CR';
const number = value => value.toLocaleString('en', { maximumFractionDigits: 2 });
const pretty = value => String(value).replace(/([a-z])([A-Z])/g, '$1 $2');
const esc = value => String(value ?? '—').replace(/[&<>"']/g, c => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
})[c]);
const details = rows => '<dl>' + rows.map(([heading, value]) => `<dt>${esc(heading)}</dt><dd>${esc(value)}</dd>`).join('') + '</dl>';
const panel = (heading, contents) => `<article><h2>${esc(heading)}</h2>${contents}</article>`;
const reasons = items => items.length ? items.map(pretty).join(', ') : 'None';
const snapshots = 'star-project-acceptance-lab-snapshot-v2';
let state;
let busy = false;

function render(next) {
    state = next;
    const offer = next.offers[next.offer];
    $('offer').innerHTML = next.offers.map(item => `<option value="${item.id}">${esc(item.code)} · ${esc(item.status)}</option>`).join('');
    $('offer').value = next.offer;
    $('inventory').value = next.stock.physical;
    $('outcome').textContent = pretty(next.outcome);
    const p = next.preview;
    $('inspectors').innerHTML = panel('Offer', details([
        ['Contract', offer.code], ['Status', offer.status], ['Cargo', offer.cargo], ['Units', offer.units],
        ['Contract / quote version', `${offer.contractVersion} / ${offer.quoteVersion}`], ['Reward', money(offer.rewardCents)],
        ['Offer expiry', offer.expiry + ' s'], ['Handling', offer.equipmentRequired ? 'Secure cargo lashing' : 'General freight'],
    ])) + panel('Acceptance preview', details([
        ['Request', `#${next.request.key} · v${next.request.contractVersion} / quote ${next.request.quoteVersion}`],
        ['Eligibility', pretty(p.status)], ['Blocking reasons', reasons(p.blocking)], ['Warnings', reasons(p.warnings)],
        ['Unknown factors', reasons(p.unknown)], ['Estimated transport cost', money(p.estimatedCostCents)],
        ['Due on acceptance', money(p.upfrontCents)], ['Remaining capacity', `${number(p.remainingKg)} kg / ${number(p.remainingM3)} m³`],
    ])) + panel('Carrier', details([
        ['Carrier', 'Fixture survey pilot'], ['Career level', '1'], ['Wallet', money(next.carrier.walletCents)],
        ['Active assignments', next.carrier.active], ['Equipment', next.carrier.equipment ? 'Cargo lashing' : 'Unavailable'],
        ['License', next.carrier.license ? 'Surface freight' : 'Unavailable'],
    ])) + panel('Vehicle', details([
        ['Vessel', 'Survey Vessel'], ['Payload', number(next.vehicle.maxKg) + ' kg'],
        ['Hold volume', number(next.vehicle.maxM3) + ' m³'], ['Loaded units', next.vehicle.loadedUnits],
        ['Committed mass', number(next.vehicle.committedKg) + ' kg'],
        ['Committed volume', number(next.vehicle.committedM3) + ' m³'],
    ])) + panel('Inventory and demand', details([
        ['Physical units', next.stock.physical], ['Available units', next.stock.available],
        ['Exposed units on fixture board', next.stock.exposure], ['Reserved units', next.stock.reserved],
        ['Demand before active commitments', next.stock.demand], ['Committed demand', next.stock.committed],
    ])) + panel('Assignment', details([
        ['Assignment ID', offer.assignment?.id], ['Carrier', offer.assignment ? (offer.assignment.npc ? 'NPC' : 'Player') : '—'],
        ['Accepted quote', offer.assignment?.quoteVersion],
        ['Agreed reward', offer.assignment ? money(offer.assignment.frozenRewardCents) : '—'],
        ['Next action', offer.status === 'Assigned' ? 'Collect at Aster Transfer' : '—'],
    ])) + panel('Transaction timeline', next.timeline.length
        ? `<ol>${next.timeline.map(step => `<li>${esc(pretty(step))}</li>`).join('')}</ol>`
        : '<dl><dd>Awaiting an action.</dd></dl>');
}

function controls() {
    document.querySelectorAll('button, select').forEach(element => { element.disabled = busy || !state; });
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

$('offer').addEventListener('change', event => request('preview', event.target.value));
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
    } else if (command === 'preview') {
        request(command, $('offer').value);
    } else if (command === 'accept' || command === 'npc') {
        request(command, $('fault').value);
    } else if (command === 'inventory') {
        request(command, $('inventory').value);
    } else if (command) {
        request(command);
    }
});
request();
