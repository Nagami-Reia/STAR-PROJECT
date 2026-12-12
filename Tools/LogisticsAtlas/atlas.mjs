import { createIndustry, profileKey, validateIndustry } from '../EconomyLab/industry.mjs';

const find = id => document.getElementById(id);
const canvas = find('map');
const context = canvas.getContext('2d');
const history = [];
let revision = -1;
let config, snapshot, world, picked, timer, drag;
let scale = 1, east = 0, north = 0;

const tones = { Distribution: '#83c7f5', Extraction: '#ffcb92', Processing: '#9ecca2' };
const coordinates = event => {
    const bounds = canvas.getBoundingClientRect();
    return [(event.clientX - bounds.left) * canvas.width / bounds.width,
        (event.clientY - bounds.top) * canvas.height / bounds.height];
};
const point = (lon, lat) => [canvas.width / 2 + lon / 360 * canvas.width * scale + east,
    canvas.height / 2 - lat / 180 * canvas.height * scale + north];
const option = (parent, value, label = value) => parent.add(Object.assign(document.createElement('option'), { value, textContent: label }));
const fail = error => { find('status').textContent = error.message; };

function reset() {
    clearInterval(timer);
    world = snapshot && config ? createIndustry(snapshot, config) : null;
    draw();
}
function loadConfiguration(value, save = true) {
    validateIndustry(value);
    config = value;
    if (save) {
        history.splice(revision + 1);
        history.push(structuredClone(value));
        revision = history.length - 1;
    }
    find('config').value = JSON.stringify(value, null, 2);
    find('cargo').replaceChildren();
    for (const item of value.cargo) option(find('cargo'), item.id, item.id + ' · ' + item.name);
    reset();
}

function draw() {
    context.fillStyle = '#0c141b';
    context.fillRect(0, 0, canvas.width, canvas.height);
    for (let longitude = -180; longitude <= 180; longitude += 30) {
        context.strokeStyle = '#273846';
        context.beginPath(); context.moveTo(...point(longitude, -90)); context.lineTo(...point(longitude, 90)); context.stroke();
        context.fillStyle = '#839aa8'; context.fillText(longitude + '°', ...point(longitude, 0));
    }
    for (let latitude = -90; latitude <= 90; latitude += 30) {
        context.beginPath(); context.moveTo(...point(-180, latitude)); context.lineTo(...point(180, latitude)); context.stroke();
        context.fillText(latitude + '°', ...point(0, latitude));
    }
    if (!world) return;
    const kind = find('facility').value;
    const region = find('region').value;
    const layer = find('layer').value;
    const cargo = find('cargo').value;
    const visible = world.nodes.filter(node => (!kind || kind === node.type) && (!region || region === String(node.region)));
    const value = node => {
        const counts = world.flows.get(node.id);
        switch (layer) {
            case 'Inventory': return world.stores.get(node.id)[cargo] ?? 0;
            case 'Stock shortage': return world.need(node, cargo);
            case 'Production': return counts[cargo + '/produced'] ?? 0;
            case 'Consumption': return (counts[cargo + '/consumed'] ?? 0) + (counts[cargo + '/recipeInputs'] ?? 0);
            case 'Incoming NPC units': return world.shipments.filter(job => job.destination === node.id && job.cargo === cargo)
                .reduce((sum, job) => sum + job.units, 0);
            case 'Offers at snapshot': return node.offers ?? 0;
            case 'Landing berths': return node.landingBerths ?? 0;
            default: return 0;
        }
    };
    const maximum = Math.max(1, ...visible.map(value));
    const chosen = world.network.nodes.get(picked);
    if (chosen) {
        context.strokeStyle = '#315166';
        const edges = [...world.network.outbound.get(chosen.id).values()].sort((a, b) => a.physicalKm - b.physicalKm).slice(0, 8);
        for (const edge of edges) {
            const to = world.network.nodes.get(edge.destination);
            if (Math.abs(chosen.longitude - to.longitude) > 180) continue;
            context.beginPath(); context.moveTo(...point(chosen.longitude, chosen.latitude)); context.lineTo(...point(to.longitude, to.latitude)); context.stroke();
        }
        const profile = config.industry.profiles[profileKey(chosen)];
        const warnings = Object.keys(profile?.targets ?? {}).filter(id => world.need(chosen, id) > 0);
        const lines = [chosen.id + ' · ' + (chosen.name || chosen.type), chosen.type + ' · Region ' + chosen.region,
            'Inventory ' + cargo + ': ' + (world.stores.get(chosen.id)[cargo] ?? 0) + ' units',
            'Outstanding shortfalls: ' + (warnings.join(', ') || 'none'),
            'Recipe inputs and outputs: ' + (profile?.recipes?.map(recipe => recipe.id + ' (' + Object.keys(recipe.inputs).join(', ') +
                ' → ' + Object.keys(recipe.outputs).join(', ') + ')').join('; ') || 'none'),
            'Incoming NPC shipments: ' + world.shipments.filter(job => job.destination === chosen.id).length,
            'Outgoing NPC shipments: ' + world.shipments.filter(job => job.origin === chosen.id).length,
            'Nearest route estimates: ' + edges.map(edge => edge.destination + ' ' + edge.physicalKm.toFixed(1) + ' km').join(', ')];
        find('details').textContent = lines.join('\n');
    }
    for (const node of visible) {
        const [x, y] = point(node.longitude, node.latitude);
        context.fillStyle = layer === 'Facility type' ? tones[node.type] ?? '#bbb' :
            `hsl(${210 - (value(node) / maximum) * 170}, 75%, 60%)`;
        context.beginPath(); context.arc(x, y, node.id === picked ? 8 : node.type === 'Distribution' ? 5 : 3.5, 0, 2 * Math.PI); context.fill();
    }
    find('legend').textContent = layer === 'Facility type'
        ? 'Blue distribution · Amber extraction · Green processing'
        : layer + ' · Blue 0 to amber ' + maximum + (layer === 'Offers at snapshot' ? ' offers' : layer === 'Landing berths' ? ' berths' : ' units');
    find('status').textContent = `${visible.length} facilities · world hour ${(world.time / 3600).toFixed(2)} · ${world.shipments.length} NPC shipments in transit`;
}

function advance(ticks) {
    if (!world) return;
    for (let i = 0; i < ticks; i++) world.step();
    draw();
}
async function fromFile(event, use) {
    try { if (event.target.files[0]) use(JSON.parse(await event.target.files[0].text())); } catch (error) { fail(error); }
}
find('network').addEventListener('change', event => fromFile(event, next => {
    createIndustry(next, config);
    snapshot = next;
    picked = null;
    find('region').replaceChildren();
    option(find('region'), '', 'All regions');
    for (const region of [...new Set(next.nodes.map(node => node.region))].sort((a, b) => a - b)) option(find('region'), region);
    reset();
}));
find('config-file').addEventListener('change', event => fromFile(event, loadConfiguration));
find('apply').onclick = () => { try { loadConfiguration(JSON.parse(find('config').value)); } catch (error) { fail(error); } };
find('undo').onclick = () => { if (revision > 0) loadConfiguration(history[--revision], false); };
find('redo').onclick = () => { if (revision < history.length - 1) loadConfiguration(history[++revision], false); };
find('export').onclick = () => {
    if (!config) return;
    const href = URL.createObjectURL(new Blob([JSON.stringify(config, null, 2)], { type: 'application/json' }));
    Object.assign(document.createElement('a'), { href, download: 'LogisticsEconomy.json' }).click();
    setTimeout(() => URL.revokeObjectURL(href), 1000);
};
find('step').onclick = () => advance(1);
find('play').onclick = () => { clearInterval(timer); timer = setInterval(() => advance(Math.max(1, Math.min(288, Number(find('speed').value)))), 250); };
find('pause').onclick = () => clearInterval(timer);
find('reset').onclick = reset;
find('advance').onclick = () => {
    if (!world) return;
    const state = world;
    let remaining = Math.ceil(Number(find('horizon').value) * 3600 / state.tickSeconds);
    const frame = () => {
        if (state !== world) return;
        const size = Math.min(48, remaining);
        advance(size);
        remaining -= size;
        if (remaining > 0) requestAnimationFrame(frame);
    };
    frame();
};
for (const id of ['region', 'facility', 'layer', 'cargo']) find(id).onchange = draw;
canvas.onwheel = event => { event.preventDefault(); scale = Math.max(.8, Math.min(12, scale * (event.deltaY < 0 ? 1.15 : .87))); draw(); };
canvas.onpointerdown = event => { drag = coordinates(event); canvas.setPointerCapture(event.pointerId); };
canvas.onpointerup = event => {
    if (!drag) return;
    const [x, y] = coordinates(event);
    const [dx, dy] = [x - drag[0], y - drag[1]];
    drag = null;
    if (Math.hypot(dx, dy) > 5) { east += dx; north += dy; }
    else if (world) {
        const region = find('region').value;
        const kind = find('facility').value;
        let best = 15;
        for (const node of world.nodes) {
            if ((region && region !== String(node.region)) || (kind && kind !== node.type)) continue;
            const [px, py] = point(node.longitude, node.latitude);
            const distance = Math.hypot(px - x, py - y);
            if (distance < best) { picked = node.id; best = distance; }
        }
    }
    draw();
};
fetch('../../Config/LogisticsEconomy.json').then(response => {
    if (!response.ok) throw new Error('Import Config/LogisticsEconomy.json to start.');
    return response.json();
}).then(value => { if (!config) loadConfiguration(value); }).catch(fail);
