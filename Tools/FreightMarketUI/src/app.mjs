import { tr } from './i18n.mjs';
import { icon } from './symbols.mjs';
import { makeFixture, scenarios } from './fixture.mjs';
import { drawMap, esc } from './map.mjs';
import { available, age, applyEvent, getOffer, importSnapshot, loadPreferences, offerField, queryOffers,
    readSnapshot, requestAssignment, savePreferences } from './market.mjs';

const $ = id => document.getElementById(id);
const preferences = loadPreferences(localStorage);
let market = readSnapshot(makeFixture(), 'fixture');
let page = 1, expanded = false, detailsMobile = false, filtersMobile = false, noticeId, previousFocus, currentQuery, scenario = 'regional';
const modal = $('modal');
const t = key => esc(tr(key,preferences.language));
const translate = key => tr(key, preferences.language);
const integer = value => new Intl.NumberFormat(preferences.language==='zh'?'zh-CN':'en').format(value);
const decimal = (n, digits=1) => new Intl.NumberFormat(preferences.language==='zh'?'zh-CN':'en',{maximumFractionDigits:digits,minimumFractionDigits:digits}).format(n);
const unit = (value,suffix,digits=0) => Number.isFinite(value)?`${decimal(value,digits)} ${suffix}`:t('missing');
const money = (value,suffix=true) => Number.isFinite(value)?`${decimal(value/100,2)}${suffix?' CR':''}`:'—';
const isNumber = x => Number.isFinite(x);
const time = seconds => isNumber(seconds)?[Math.floor(seconds/3600)%24,Math.floor(seconds/60)%60,Math.floor(seconds)%60].map(n=>String(n).padStart(2,'0')).join(':'):'—';
const remaining = item => {
    const seconds=age(item,market.worldTime);
    if(seconds===null)return '—';
    const minutes=Math.floor(seconds/60);
    return minutes>=60?`${Math.floor(minutes/60)}h ${String(minutes%60).padStart(2,'0')}m`:`${minutes}m`;
};
const name = (id, short=false) => {
    const node=market.facilities[id];
    return esc((preferences.language==='zh'&&node?.zh)|| (short&&node?.short) || node?.name || id || translate('missing'));
};
const cargoName = item => esc((preferences.language==='zh'&&item?.cargoZh) || item?.cargoName || item?.cargoId || translate('missing'));
const save = () => savePreferences(localStorage,preferences);
const button = (action,label,graphic='',classes='',ex='') =>
    `<button type="button" class="${classes}" data-action="${action}" ${ex}>${graphic?icon(graphic):''}${label}</button>`;
const iconButton = (action,key,graphic,ex='') => button(action,'',graphic,'icon-button',`title="${t(key)}" aria-label="${t(key)}" ${ex}`);
const heading = (key,glyph,right='') => `<div class="panel-heading"><h2>${icon(glyph)}${t(key)}</h2>${right}</div>`;
const pill = value => `<span class="pill ${esc(value)}">${t(value??'unknown')}</span>`;
const values = fields => fields?.length?fields.map(value=>t(value)).join(', '):t('noRequirements');
const reason = value => {
    const [kind,detail]=String(value).split('/');
    if(kind==='equipment'||kind==='license')return `${t(kind)} · ${esc(detail)}`;
    return t(value);
};
const explain = items => (items??[]).map(item=>`<div class="warn-box">${reason(item)}</div>`).join('');
const definition = (key,value) => `<dt>${t(key)}</dt><dd>${value??t('missing')}</dd>`;
const group = (key,body,open=false) => `<div class="inspect-section"><details ${open?'open':''} data-detail="${key}"><summary>${t(key)}</summary>${body}</details></div>`;

const columns = {
    cargoName:['cargo',126], origin:['origin',77], destination:['destination',87], service:['service',65],
    massKg:['mass',53], distanceKm:['distance',62], durationMinutes:['duration',49], rewardCents:['reward',70],
    netCents:['net',72], remaining:['remaining',67], eligibility:['eligibility',75], id:['id',75],
    difficulty:['difficulty',51], volumeM3:['volume',51], rate:['rate',75], pickupDistanceKm:['distancePickup',65]
};
const sorts = [['remaining','remaining','asc'],['distanceKm','distance','asc'],['pickupDistanceKm','distancePickup','asc'],
    ['rewardCents','reward','desc'],['netCents','net','desc'],['rate','rate','desc'],['difficulty','difficulty','asc'],
    ['durationMinutes','duration','asc']];

function ensureSelection() {
    currentQuery=queryOffers(market,{...preferences,page,pageSize:preferences.compact?16:12});
    page=currentQuery.page;
    if(!getOffer(market,preferences.selected))preferences.selected=currentQuery.rows[0]?.id??null;
}
function announce(message) {
    $('announcement').textContent=message;
    clearTimeout(noticeId);
    noticeId=setTimeout(()=>{$('announcement').textContent='';},4400);
}
function uiHeader() {
    const location=market.facilities[market.currentFacility];
    $('masthead').innerHTML=`<a class="brand" href="./" aria-label="STAR-PROJECT Freight Market">${icon('brand',34)}<span><strong>STAR-PROJECT</strong><small>${t('terminal')}</small></span></a>
      <div class="ident"><span class="kicker">${esc(location?.planet??translate('missing'))} ${location?` · ${t('region')} ${String(location.region??'').padStart(2,'0')}`:''}</span>
      <strong>${name(market.currentFacility)}</strong></div>
      <div class="head-right"><div class="status-cell"><span class="kicker">${t('vehicle')}</span><strong>${esc(market.vehicle?.name??translate('missing'))}</strong></div>
      <div class="status-cell time"><span class="kicker">${t('clock')}</span><strong>${time(market.worldTime)}</strong></div>
      <div class="status-cell value"><span class="kicker">${t('credits')}</span><strong>${money(market.vehicle?.balanceCents)}</strong></div>
      <div class="mode ${market.connection}">${t(market.connection)}</div></div>`;
    $('market-nav').innerHTML=`<div class="nav-left"><span class="kicker">${t('markets')}</span><div class="scopes" aria-label="${t('markets')}">
      ${['local','regional','network'].map(key=>button('scope',t(key),'','',`data-scope="${key}" aria-pressed="${preferences.scope===key}"`)).join('')}</div></div>
      <div class="nav-actions">
        ${(preferences.filtersHidden||innerWidth<=650)?iconButton('toggle-filters','showFilters','sliders'):''}
        ${(preferences.inspectorHidden||innerWidth<=920)?iconButton('toggle-inspector','showDetails','box'):''}
        <a class="jobs-link" href="active-jobs.html?lang=${preferences.language}">${t('activeJobs')}</a>
        ${button('import',t('import'),'upload')}${button('scenarios',t('demo'),'clock')}
        ${iconButton('settings','settings','sliders')}${button('language',preferences.language==='zh'?'EN':'中文','','mono','aria-label="Language / 语言"')}
      </div>`;
}

function choiceList(key) {
    if(key==='returnLoad')return ['true','false'];
    const options = Object.values(market.offers).flatMap(item=>{
        const value=offerField(item,key,market);
        return (Array.isArray(value)?value:[value]).filter(value=>value!==undefined&&value!==null&&value!=='').map(String);
    });
    if (preferences.filters[key]) options.push(String(preferences.filters[key]));
    return [...new Set(options)].sort((a,b)=>a.localeCompare(b,'en',{numeric:true}));
}
function filterSelect(key) {
    const label = value => key==='origin'||key==='destination'?name(value,true):
        key==='returnLoad'?t(value==='true'?'yes':'no'):t(value);
    return `<label>${t(key)}<select data-filter="${key}"><option value="">${t('all')}</option>
      ${choiceList(key).map(value=>`<option value="${esc(value)}" ${String(preferences.filters[key])===value?'selected':''}>${label(value)}</option>`).join('')}</select></label>`;
}
function filterRange(key,suffix) {
    return `<div class="field-pair">${['Min','Max'].map(edge=>`<label>${t(key)} · ${t(edge==='Min'?'minimum':'maximum')} ${suffix}<input type="number" step="any"
      data-filter="${key+edge}" value="${esc(preferences.filters[key+edge]??'')}" placeholder="—"></label>`).join('')}</div>`;
}
function filtersPanel() {
    const opened=new Set([...$('filters').querySelectorAll('details[open]')].map(e=>e.dataset.group));
    const first=!$('filters').textContent;
    const block=(key,content)=>`<details class="filter-group" data-group="${key}" ${opened.has(key)||(first&&['scope','cargo','contract'].includes(key))?'open':''}>
      <summary>${t(key)}</summary><div class="filter-inner">${content}</div></details>`;
    const v=market.vehicle;
    $('filters').innerHTML=heading('filters','sliders',button('reset',t('clear'),'','simple')+iconButton('toggle-filters','close','left'))+
      `<div class="filter-body"><label class="searchbox">${icon('search')}<input data-filter="search" aria-label="${t('search')}" placeholder="${t('searchHint')}" value="${esc(preferences.filters.search??'')}"></label>
      <label class="check-row" title="${t('eligibleHint')}"><input type="checkbox" data-filter="eligible" ${preferences.filters.eligible?'checked':''}>${t('eligible')}</label>
      ${block('scope',filterSelect('origin')+filterSelect('destination')+filterRange('distance','km')+filterSelect('region')+filterSelect('planet'))}
      ${block('cargo',filterSelect('category')+filterSelect('tier')+filterSelect('size')+filterRange('mass','kg')+filterRange('volume','m³')+filterSelect('tag'))}
      ${block('contract',filterSelect('service')+filterSelect('difficulty')+filterRange('reward','CR')+filterRange('net','CR')+filterRange('duration','min')+filterRange('remaining','min'))}
      ${block('transport',filterSelect('mode')+filterSelect('eligibility')+filterSelect('equipment')+filterSelect('license')+filterSelect('returnLoad'))}
      </div><div class="vehicle-strip"><span class="kicker">${t('vehicle')}</span><b>${esc(v?.name??translate('missing'))}</b>
      <div class="mono">${unit(v?.availableMassKg,'kg')} / ${unit(v?.maxMassKg,'kg')}</div>
      ${v?.maxMassKg>0&&isNumber(v.availableMassKg)?`<div class="progress"><span style="width:${Math.max(0,Math.min(100,100*(1-v.availableMassKg/v.maxMassKg)))}%"></span></div>`:''}</div>`;
}
function cell(item,key) {
    switch(key){
        case 'cargoName':return icon(item.category,13)+cargoName(item);
        case 'origin':case 'destination':return name(item[key],true);
        case 'service':return t(item.service??'missing');
        case 'eligibility':return pill(item.eligibility);
        case 'rewardCents':case 'netCents':return money(item[key],false);
        case 'rate':return money(offerField(item,key,market),false);
        case 'massKg':return isNumber(item.massKg)?`${integer(item.massKg)} kg`:'—';
        case 'volumeM3':return unit(item.volumeM3,'m³',2);
        case 'durationMinutes':return isNumber(item.durationMinutes)?`${decimal(item.durationMinutes,1)}m`:'—';
        case 'distanceKm':case 'pickupDistanceKm':return isNumber(item[key])?`${integer(item[key])} km`:'—';
        case 'difficulty':return isNumber(item.difficulty)?`D${item.difficulty}`:'—';
        case 'remaining':return remaining(item);
        case 'id':return esc(item.displayCode??item.id);
        default:return '—';
    }
}
function book() {
    const filterCount=Object.values(preferences.filters).filter(value=>value!==false&&value!==''&&value!=null).length;
    $('book-toolbar').innerHTML=`<div class="page-title"><strong>${t('title')}</strong><small>${integer(currentQuery.count)} ${t('offerCount')} · ${t(preferences.scope)} ${market.mode==='snapshot'?' · '+t('dataScope'):''}</small></div>
     <div class="book-actions"><select aria-label="${t('sort')}" data-action="sort-select">${sorts.map(([key,label,order])=>
        `<option value="${key}:${order}" ${preferences.sort===key&&preferences.order===order?'selected':''}>${t(label)}</option>`).join('')}</select>
     ${button('columns',t('columns'),'sliders')}${button('compare',`${t('compare')}${preferences.compare.length?' ('+preferences.compare.length+')':''}`,'compare')}</div>`;
    const scroll=$('book-scroll'), lastTop=scroll.scrollTop, lastLeft=scroll.scrollLeft;
    const list=preferences.columns.filter(key=>columns[key]);
    if(currentQuery.rows.length) {
        scroll.innerHTML=`<table class="market-table" aria-label="${t('title')}"><colgroup><col style="width:29px">
          ${list.map(key=>`<col data-col="${key}" style="width:${preferences.widths[key]??columns[key][1]}px">`).join('')}</colgroup>
          <thead><tr><th class="sticky pick-cell" scope="col" title="${t('compare')}">${icon('compare',12)}</th>
          ${list.map(key=>`<th scope="col" data-col="${key}" ${preferences.sort===key?`aria-sort="${preferences.order==='asc'?'ascending':'descending'}"`:''}>
            <button type="button" data-sort="${key}">${t(columns[key][0])}${preferences.sort===key?(preferences.order==='asc'?' ↑':' ↓'):''}</button><span class="column-grip" data-resize-column="${key}"></span></th>`).join('')}</tr></thead>
          <tbody>${currentQuery.rows.map((item,index)=>`<tr data-row="${esc(item.id)}" tabindex="${item.id===preferences.selected || index===0 && !currentQuery.rows.some(row=>row.id===preferences.selected)?0:-1}" aria-selected="${item.id===preferences.selected}" title="${esc(item.displayCode??item.id)} · ${t('double')}">
            <td class="sticky pick-cell"><input type="checkbox" data-compare="${esc(item.id)}" aria-label="${t('compare')} ${esc(item.displayCode??item.id)}" ${preferences.compare.includes(item.id)?'checked':''}></td>
            ${list.map(key=>`<td data-col="${key}" class="${key==='cargoName'?'cargo-cell':['origin','destination','service','eligibility'].includes(key)?'':'mono'}${key==='netCents'?' positive':''}${key==='remaining'&&age(item,market.worldTime)<5400?' warn':''}">${cell(item,key)}</td>`).join('')}</tr>`).join('')}</tbody></table>`;
    } else {
        scroll.innerHTML=`<div class="empty-state">${icon('box',34)}<strong>${t('noMarket')}</strong><p>${t('noMarketHelp')}</p>${button('reset',t('clear'))}</div>`;
    }
    scroll.scrollTop=lastTop;scroll.scrollLeft=lastLeft;
    $('book-footer').innerHTML=`<span>${t('keyboard')}</span><span>${filterCount?filterCount+' '+t('filterCount'):''}</span><div class="inline-actions">
      ${iconButton('previous','previous','left',page<=1?'disabled':'')}<span class="mono">${page} / ${currentQuery.pages}</span>
      ${iconButton('next','next','right',page>=currentQuery.pages?'disabled':'')}</div>`;
}
function inspect() {
    const pane=$('inspector'), pos=pane.querySelector('.inspector-main')?.scrollTop??0;
    const expandedKeys=new Set([...pane.querySelectorAll('details[open]')].map(e=>e.dataset.detail));
    const item=getOffer(market,preferences.selected);
    const top=heading('inspector','box',iconButton('toggle-inspector','close','right'));
    if(!item){pane.innerHTML=top+`<div class="empty-state">${icon('target',34)}<p>${t('noSelection')}</p></div>`;return;}
    const v=market.vehicle, enabled=available(item,market.worldTime)&&market.connection!=='disconnected';
    const finances=`<dl>${definition('reward',money(item.rewardCents))}${definition('estimated',money(item.costCents))}
      ${definition('operating',money(item.transportCents))}${definition('pickupCost',money(item.pickupCents))}
      ${definition('handling',money(item.handlingCents))}${definition('insurance',money(item.insuranceCents))}
      ${definition('risk',money(item.riskCents))}${definition('playerCost',money(item.playerCostCents))}
      ${definition('rate',money(offerField(item,'rate',market)))}${definition('actual',money(item.settlementCents))}</dl>`;
    const facts=`<dl>${definition('client',esc(item.client??translate('missing')))}${definition('units',isNumber(item.quantity)?integer(item.quantity):t('missing'))}
      ${definition('unitMass',item.quantity>0?unit(item.massKg/item.quantity,'kg',1):t('missing'))}${definition('mass',unit(item.massKg,'kg',1))}
      ${definition('volume',unit(item.volumeM3,'m³',2))}${definition('declared',money(item.declaredCents))}
      ${definition('pickup',esc(item.pickup??translate('missing')))}${definition('delivery',esc(item.delivery??translate('missing')))}
      ${definition('distancePickup',unit(item.pickupDistanceKm,'km'))}${definition('mode',values(item.modes))}
      ${definition('tag',values(item.tags))}</dl>`;
    const timeline=`<dl>${definition('quoteAt',time(item.createdAt))}${definition('offerDeadline',time(item.expiresAt))}
      ${definition('pickupDeadline',time(item.pickupDeadline))}${definition('deliveryDeadline',isNumber(item.deliveryAllowanceSeconds)?
      unit(item.deliveryAllowanceSeconds/60,'min',1)+' '+t('minutesOffset'):t('missing'))}
      ${definition('window',isNumber(item.deliveryWindowStartsAfterSeconds)?unit(item.deliveryWindowStartsAfterSeconds/60,'min',1)+' '+t('minutesOffset'):t('missing'))}</dl>`;
    pane.innerHTML=top+`<div class="inspector-main"><div class="inspect-hero">
      <div class="inspect-meta"><span class="mono">${esc(item.displayCode??item.id)}</span>${pill(item.status)}</div>
      <h3>${icon(item.category,19)}${cargoName(item)}</h3>
      <div class="tagline">${t(item.category??'missing')} ${isNumber(item.tier)?'· T'+item.tier:''} ${item.size?'· '+esc(item.size):''}</div>
      <div class="tag-row"><span class="tag">${t(item.service??'missing')}</span><span class="tag">${t('quote')} v${esc(item.quoteVersion??'—')}</span>
      <span class="tag">D${esc(item.difficulty??'—')}</span></div>
      ${item.revised?`<p class="warn-box">${t('newlyRevised')}</p>`:''}
      ${enabled?'':`<p class="warn-box critical">${t(item.reason??(market.connection==='disconnected'?'disconnected':'unavailable'))}</p>`}
      </div>
      <div class="route-strip"><div><span class="kicker">${t('origin')}</span><b title="${name(item.origin)}">${name(item.origin,true)}</b><small>${esc(item.origin)}</small></div>
      ${icon('arrow')}<div><span class="kicker">${t('destination')}</span><b title="${name(item.destination)}">${name(item.destination,true)}</b><small>${esc(item.destination)}</small></div></div>
      <div class="inspect-section"><div class="money-grid">
      <div><small>${t('reward')} / CR</small><strong>${money(item.rewardCents,false)}</strong></div>
      <div><small>${t('estimated')} / CR</small><strong>${money(item.costCents,false)}</strong></div>
      <div><small>${t('net')} / CR</small><strong class="positive">${money(item.netCents,false)}</strong></div></div></div>
      <section class="inspect-section"><h3>${t('requirements')}${pill(item.eligibility)}</h3>
      <dl>${definition('availableMass',unit(v?.availableMassKg,'kg'))}${definition('availableVolume',unit(v?.availableVolumeM3,'m³',2))}
      ${definition('equipment',values(item.equipment))}${definition('license',values(item.licenses))}</dl>
      ${explain(item.blocking)}${explain(item.warnings)}${explain(item.unknown)}</section>
      <section class="inspect-section"><h3>${t('rationale')}</h3><p class="note">${esc((preferences.language==='zh'&&item.marketReasonZh)||item.marketReason||translate('missing'))}</p></section>
      ${group('overview',facts,expandedKeys.has('overview'))}
      ${group('schedule',timeline,expandedKeys.has('schedule'))}
      ${group('financial',finances,expandedKeys.has('financial'))}
      ${group('difficulty',['operational','timePressure','financialExposure','complexity','handlingRisk'].map((key,i)=>{
        const score=item.difficultyFactors[i];
        return `<div class="gauge"><span>${t(key)}</span>${isNumber(score)?`<progress value="${Math.max(0,Math.min(1,score))}" max="1" aria-label="${t(key)}"></progress><span class="mono">${Math.round(score*100)}</span>`:`<span>${t('missing')}</span>`}</div>`;
      }).join(''),expandedKeys.has('difficulty'))}
      </div><div class="inspect-cta">${iconButton('compare-selected',preferences.compare.includes(item.id)?'compareRemove':'compareAdd','compare',
        `aria-pressed="${preferences.compare.includes(item.id)}"`)}
      ${button(enabled?'preview':'back-market',t(enabled?'preview':'back'),enabled?'arrow':'left','primary')}</div>`;
    pane.querySelector('.inspector-main').scrollTop=pos;
}
function mapPanel() {
    const item=getOffer(market,preferences.selected);
    $('map-panel').innerHTML=heading('routeMap','target',`<div class="inline-actions">
      ${iconButton('toggle-facilities','facilityLayer','box',`aria-pressed="${preferences.map.facilities}"`)}
      ${iconButton('toggle-routes','routeLayer','arrow',`aria-pressed="${preferences.map.routes}"`)}
      ${iconButton('expand',expanded?'smaller':'bigger','expand')}</div>`)+drawMap(market,item,preferences,t,preferences.language)+
      `<div class="map-legend"><span><i></i>${t('loaded')}</span><span><i class="empty"></i>${t('emptyLeg')}</span>
      <span><i class="return"></i>${t('returnLeg')}</span><span><i class="unavailable"></i>${t('unavailableLeg')}</span>
      ${market.plannedRoute?.length>1?`<span><i class="planned"></i>${t('scheduledLeg')}</span>`:''}</div>`;
}
function layout() {
    const workspace=$('workspace');
    const small=innerWidth<1180;
    workspace.style.setProperty('--left',`${small?Math.min(preferences.left,185):preferences.left}px`);
    workspace.style.setProperty('--right',`${small?Math.min(preferences.right,293):preferences.right}px`);
    workspace.style.setProperty('--map-height',`${preferences.mapHeight}px`);
    workspace.classList.toggle('without-filters',preferences.filtersHidden);
    workspace.classList.toggle('without-inspector',preferences.inspectorHidden&&!detailsMobile);
    workspace.classList.toggle('mobile-inspector',detailsMobile);
    workspace.classList.toggle('mobile-filters',filtersMobile);
    workspace.classList.toggle('map-expanded',expanded);
    document.body.classList.toggle('compact',Boolean(preferences.compact));
    document.body.classList.toggle('reduce-motion',preferences.reducedMotion);
    document.documentElement.lang=preferences.language==='zh'?'zh-CN':'en';
}
function render({header=false, filters=false}={}) {
    ensureSelection();
    layout();
    if(header)uiHeader();
    if(filters)filtersPanel();
    book();inspect();mapPanel();
    $('statusbar').innerHTML=`<span>${market.mode==='snapshot'?t('snapshot'):t('fixture')} · ${t('version')} ${integer(market.revision)}</span>
      <span>${button('events',t('eventLog')+' · '+market.events.length,'','simple')}</span><a href="design-system.html?lang=${preferences.language}">${t('design')} ↗</a>`;
    save();
}

function openModal(label, contents) {
    if (!modal.open) previousFocus = document.activeElement;
    modal.innerHTML = heading(label, 'box', iconButton('close-modal', 'close', 'close')) +
        `<div class="dialog-body">${contents}</div>`;
    modal.setAttribute('aria-label', translate(label));
    if (!modal.open) modal.showModal();
}
modal.addEventListener('close', () => {
    const row = $('book-scroll').querySelector('[tabindex="0"]');
    (previousFocus?.isConnected ? previousFocus : row)?.focus({preventScroll:true});
});

function compareDialog() {
    const items = preferences.compare.map(id => getOffer(market, id)).filter(Boolean);
    const keys = ['cargoName', 'origin', 'destination', 'service', 'massKg', 'volumeM3', 'distanceKm',
        'durationMinutes', 'rewardCents', 'netCents', 'rate', 'remaining', 'eligibility'];
    const valuesByKey = key => items.map(item => `<td>${cell(item,key)}</td>`).join('');
    openModal('compare', items.length < 2 ? `<p>${t('compareLimit')}</p>` :
        `<div class="dialog-table"><table><thead><tr><th scope="col">${t('contract')}</th>${items.map(item =>
            `<th scope="col">${esc(item.displayCode??item.id)} ${pill(item.status)}</th>`).join('')}</tr></thead><tbody>
            ${keys.map(key => `<tr><th scope="row">${t(columns[key][0])}</th>${valuesByKey(key)}</tr>`).join('')}
        </tbody></table></div>`);
}

function setCompare(id, enabled) {
    if (enabled && preferences.compare.length < 4) preferences.compare.push(id);
    else if (!enabled) preferences.compare = preferences.compare.filter(value => value !== id);
    else announce(translate('compareLimit'));
    render();
}

let assignment;
function assignmentDialog() {
    const item = getOffer(market,preferences.selected);
    if (!available(item,market.worldTime)) return;
    assignment = {id:item.id, quoteVersion:item.quoteVersion, contractVersion:item.contractVersion};
    const canConfirm = ['compatible','warning'].includes(item.eligibility) && market.mode === 'fixture';
    openModal('preview', `<h3>${cargoName(item)} · ${esc(item.displayCode??item.id)}</h3>
      <p class="note">${t(market.mode==='fixture'?'previewFixture':'previewSnapshot')}</p>
      <dl>${definition('origin',name(item.origin))}${definition('destination',name(item.destination))}
      ${definition('client',esc(item.client??translate('missing')))}${definition('mass',unit(item.massKg,'kg',1))}
      ${definition('quote','v'+esc(item.quoteVersion??'—'))}${definition('reward',money(item.rewardCents))}
      ${definition('estimated',money(item.costCents))}${definition('net',money(item.netCents))}${definition('eligibility',pill(item.eligibility))}
      ${Number.isFinite(item.upfrontCents)?definition('upfront',money(item.upfrontCents)):''}
      ${Number.isFinite(item.pickupFeeCents)?definition('pickupFee',money(item.pickupFeeCents)):''}</dl>
      ${explain(item.blocking)}${explain(item.warnings)}${explain(item.unknown)}
      <div class="dialog-actions">${button('close-modal',t('back'))}${canConfirm?button('confirm',t('simulate'),'arrow','primary'):''}</div>`);
}

function setScenario(key) {
    scenario=key;
    market=readSnapshot(makeFixture(scenario),'fixture');
    preferences.scope=['100','1000'].includes(scenario)?'network':'regional';
    preferences.selected=null;
    preferences.compare=[];
    preferences.filters={};
    page=1;
    render({header:true,filters:true});
    const initialEvent={revision:'evtRevise',expiry:'evtExpire',npc:'evtAssign'}[scenario];
    if(initialEvent) simulate(initialEvent);
}
const eventKeys=['evtPublish','evtRevise','evtExpire','evtWithdraw','evtAssign','evtDisconnect','evtRestore','evtAdvance'];
function scenarioDialog() {
    openModal('demo', `<h3>${t('fixtureScenarios')}</h3><div class="scenario-grid">${scenarios.map(key =>
        button('scenario',t('demo_'+key),'','',`data-scenario="${key}" aria-pressed="${market.mode==='fixture'&&scenario===key}"`)).join('')}</div>
        ${market.mode==='fixture'?`<h3>${t('eventActions')}</h3><div class="scenario-grid">${eventKeys.map(key =>
            button('simulate-event',t(key),'','',`data-event="${key}" ${['evtRevise','evtExpire','evtWithdraw','evtAssign'].includes(key)&&
            !available(getOffer(market,preferences.selected),market.worldTime)?'disabled':''}`)).join('')}</div>`:''}`);
}
function simulate(key) {
    if(market.mode!=='fixture')return;
    const item=getOffer(market,preferences.selected), sequence=market.eventSequence+1;
    const event={sequence,revision:market.revision+1,id:item?.id,time:market.worldTime};
    switch(key){
        case 'evtPublish': {
            const id='FMR/NEW-'+sequence;
            Object.assign(event,{id,type:'published',reason:'newOffer',offer:{...makeFixture().offers[0],id,
                displayCode:'FR-N'+sequence,createdAt:market.worldTime,expiresAt:market.worldTime+90*60}});
            break;
        }
        case 'evtRevise':
            if(!available(item,market.worldTime))return;
            Object.assign(event,{type:'revised',reason:'worldConditionsChanged',offer:{quoteVersion:item.quoteVersion+1,
                contractVersion:item.contractVersion+1,rewardCents:item.rewardCents+5200,netCents:item.netCents+5200}});
            break;
        case 'evtExpire': Object.assign(event,{type:'expired',reason:'offerWindowClosed'});break;
        case 'evtWithdraw': Object.assign(event,{type:'withdrawn',reason:'worldConditionsChanged'});break;
        case 'evtAssign': Object.assign(event,{type:'assigned',reason:'npcAssigned'});break;
        case 'evtDisconnect': Object.assign(event,{type:'disconnected',id:null});break;
        case 'evtRestore': Object.assign(event,{type:'restored',id:null});break;
        case 'evtAdvance': Object.assign(event,{type:'clockEvent',id:null,time:market.worldTime+1800});break;
        default: return;
    }
    market = applyEvent(market,event);
    render({header:true,filters:true});
    announce(translate(event.type));
}
function eventDialog() {
    openModal('eventLog',market.events.length?`<ol class="event-log">${market.events.slice().reverse().map(e=>
        `<li><time class="mono">${time(e.time)}</time><div><b>${t(e.type)}</b> <span class="mono">${esc(e.id)}</span>
        ${e.reason?`<small>${reason(e.reason)}</small>`:''}</div></li>`).join('')}</ol>`:`<p>${t('noEvents')}</p>`);
}
function displayDialog(onlyColumns=false) {
    const check=(key,label,value,attribute='data-setting')=>`<label class="check-row"><input type="checkbox" ${attribute}="${key}" ${value?'checked':''}>${t(label)}</label>`;
    openModal(onlyColumns?'columns':'settings',`${onlyColumns?'':check('compact','compact',preferences.compact)+
        check('reducedMotion','reducedMotion',preferences.reducedMotion)+check('labels','mapLabels',preferences.map.labels!==false)}
        <h3>${t('columns')}</h3><div class="column-grid">${Object.entries(columns).map(([key,[label]])=>
            check(key,label,preferences.columns.includes(key),'data-column')).join('')}</div>`);
}
function focusRow() {
    const row=[...$('book-scroll').querySelectorAll('[data-row]')].find(row=>row.dataset.row===preferences.selected);
    (row??$('book-scroll').querySelector('[tabindex="0"]'))?.focus({preventScroll:true});
}
function focusMap() { $('chart')?.focus({preventScroll:true}); }
function select(id, show=false, focus=false) {
    preferences.selected=id;
    if(show){
        preferences.inspectorHidden=false;
        detailsMobile=true;
    }
    render({header:show});
    if(focus)focusRow();
}
const clamp=(value,min,max)=>Math.min(max,Math.max(min,value));
function zoom(factor,keyboard=false) {
    preferences.map.zoom=clamp(preferences.map.zoom*factor,.65,6);
    mapPanel();
    save();
    if(keyboard)focusMap();
}
function moveMap(x,y,keyboard=false) {
    preferences.map.x=clamp(preferences.map.x+x,-1800,1800);
    preferences.map.y=clamp(preferences.map.y+y,-1400,1400);
    mapPanel();
    save();
    if(keyboard)focusMap();
}
function setFilter(control) {
    const key=control.dataset.filter;
    if (control.type==='checkbox') preferences.filters[key]=control.checked;
    else if (control.value==='') delete preferences.filters[key];
    else if (control.type==='number' && Number.isFinite(control.valueAsNumber)) preferences.filters[key]=control.valueAsNumber;
    else preferences.filters[key]=control.value;
    page=1;
    render();
}
document.addEventListener('input',event=>{
    const input=event.target;
    if(input.matches('input[data-filter]:not([type=checkbox])'))setFilter(input);
});
document.addEventListener('change',event=>{
    const input=event.target;
    if(input.matches('select[data-filter],input[data-filter][type=checkbox]'))setFilter(input);
    else if(input.dataset.compare)setCompare(input.dataset.compare,input.checked);
    else if(input.dataset.action==='sort-select'){
        [preferences.sort,preferences.order]=input.value.split(':');
        page=1;
        render();
        $('book-toolbar').querySelector('select')?.focus();
    }else if(input.dataset.setting){
        if(input.dataset.setting==='labels')preferences.map.labels=input.checked;
        else preferences[input.dataset.setting]=input.checked;
        render();
    }else if(input.dataset.column){
        if(input.checked)preferences.columns=Object.keys(columns).filter(key=>key===input.dataset.column||preferences.columns.includes(key));
        else if(preferences.columns.length>1)preferences.columns=preferences.columns.filter(key=>key!==input.dataset.column);
        else input.checked=true;
        render();
    }
});
$('snapshot-file').addEventListener('change',async event=>{
    const input=event.currentTarget,file=input.files[0];
    input.value='';
    if(!file)return;
    try {
        const refresh=market.mode==='snapshot';
        market=importSnapshot(JSON.parse(await file.text()),market);
        if(!market.facilities[market.currentFacility])preferences.scope='network';
        if(!refresh){
            preferences.filters={};
            preferences.compare=[];
            page=1;
        }
        render({header:true,filters:true});
        announce(translate('snapshotLoaded'));
    } catch { announce(translate('snapshotInvalid')); }
});

const actions={
    scope:node=>{preferences.scope=node.dataset.scope;page=1;preferences.map.fit=null;render({header:true});},
    reset:()=>{preferences.filters={};page=1;render({filters:true});},
    import:()=>$('snapshot-file').click(),
    scenarios:scenarioDialog, settings:()=>displayDialog(), columns:()=>displayDialog(true), events:eventDialog,
    compare:compareDialog, 'close-modal':()=>modal.close(),
    'compare-selected':()=>setCompare(preferences.selected,!preferences.compare.includes(preferences.selected)),
    preview:assignmentDialog,
    confirm:()=>{
        const result=requestAssignment(market,assignment);
        if(result.market)market=result.market;
        modal.close();render();announce(translate(result.outcome));
    },
    scenario:node=>{modal.close();setScenario(node.dataset.scenario);},
    'simulate-event':node=>{modal.close();simulate(node.dataset.event);},
    'toggle-filters':()=>{if(innerWidth<=650)filtersMobile=!filtersMobile;else preferences.filtersHidden=!preferences.filtersHidden;render({header:true});},
    'toggle-inspector':()=>{if(innerWidth<=920)detailsMobile=!detailsMobile;else preferences.inspectorHidden=!preferences.inspectorHidden;render({header:true});},
    'back-market':()=>{detailsMobile=false;focusRow();layout();},
    'toggle-facilities':()=>{preferences.map.facilities=!preferences.map.facilities;mapPanel();save();},
    'toggle-routes':()=>{preferences.map.routes=!preferences.map.routes;mapPanel();save();},
    expand:()=>{expanded=!expanded;layout();mapPanel();},
    fit:()=>{Object.assign(preferences.map,{fit:preferences.map.fit==='route'?null:'route',zoom:1,x:0,y:0});mapPanel();save();},
    previous:()=>{page--;render();$('book-scroll').scrollTop=0;},
    next:()=>{page++;render();$('book-scroll').scrollTop=0;},
    language:()=>{preferences.language=preferences.language==='en'?'zh':'en';render({header:true,filters:true});}
};
function pickFacility(id) {
    preferences.scope='network';
    preferences.filters.origin=id;
    page=1;
    render({header:true,filters:true});
}
document.addEventListener('click',event=>{
    const target=event.target;
    const actionable=target.closest('[data-action]:not(select)');
    if(actionable){actions[actionable.dataset.action]?.(actionable);return;}
    const sortable=target.closest('[data-sort]');
    if(sortable){
        const sort=sortable.dataset.sort;
        preferences.order=preferences.sort===sort&&preferences.order==='asc'?'desc':'asc';
        preferences.sort=sort;page=1;render();
        $('book-scroll').querySelector(`[data-sort="${sort}"]`)?.focus();
        return;
    }
    const magnification=target.closest('[data-zoom]');
    if(magnification){zoom(Number(magnification.dataset.zoom));return;}
    const facility=target.closest('[data-facility]');
    if(facility){pickFacility(facility.dataset.facility);return;}
    const row=target.closest('[data-row]');
    if(row&&!target.closest('input')&&(row.dataset.row!==preferences.selected||innerWidth<=920))
        select(row.dataset.row,innerWidth<=920,true);
});
$('book-scroll').addEventListener('dblclick',event=>{
    const row=event.target.closest('[data-row]');
    if(row&&!event.target.closest('input'))select(row.dataset.row,true,true);
});
const splits={'left-split':['left',1,160,360],'right-split':['right',-1,245,460],'map-split':['mapHeight',-1,170,620]};
function adjustSplit(id,delta,start) {
    const [key,direction,min,max]=splits[id];
    preferences[key]=clamp((start??preferences[key])+delta*direction,min,max);
    layout();
}
document.addEventListener('keydown',event=>{
    const node=event.target, key=event.key;
    if(node.matches('[data-row]')){
        if(key==='Enter'){event.preventDefault();select(node.dataset.row,true);$('inspector').querySelector('button')?.focus();}
        else if(key==='ArrowDown'||key==='ArrowUp'){
            event.preventDefault();
            const next=key==='ArrowDown'?node.nextElementSibling:node.previousElementSibling;
            if(next)select(next.dataset.row,false,true);
        }
    }else if(node.id==='chart'){
        const step={ArrowLeft:[-24,0],ArrowRight:[24,0],ArrowUp:[0,-24],ArrowDown:[0,24]}[key];
        if(step){event.preventDefault();moveMap(...step,true);}
        else if(['+','=','-'].includes(key)){event.preventDefault();zoom(key==='-'?.8:1.25,true);}
    }else if(node.dataset.facility&&['Enter',' '].includes(key)){
        event.preventDefault();pickFacility(node.dataset.facility);focusRow();
    }else if(splits[node.id]&&['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(key)){
        event.preventDefault();adjustSplit(node.id,['ArrowLeft','ArrowUp'].includes(key)?-12:12);save();
    }
});
$('map-panel').addEventListener('wheel',event=>{
    if(!event.target.closest('svg')||event.ctrlKey)return;
    event.preventDefault();zoom(event.deltaY>0?.8:1.25);
},{passive:false});

let drag;
document.addEventListener('pointerdown',event=>{
    if(event.button!==0)return;
    const target=event.target;
    if(splits[target.id]){
        const [key]=splits[target.id];
        drag={type:'split',id:target.id,start:preferences[key],x:event.clientX,y:event.clientY};
    }else if(target.dataset.resizeColumn){
        const key=target.dataset.resizeColumn;
        drag={type:'column',key,start:preferences.widths[key]??columns[key][1],x:event.clientX};
    }else if(target.closest('#chart')&&!target.closest('[data-facility]')){
        drag={type:'map',x:event.clientX,y:event.clientY,w:$('chart').getBoundingClientRect().width};
    }
});
document.addEventListener('pointermove',event=>{
    if(!drag)return;
    const dx=event.clientX-drag.x, dy=event.clientY-drag.y;
    if(drag.type==='split')adjustSplit(drag.id,drag.id==='map-split'?dy:dx,drag.start);
    else if(drag.type==='column'){
        preferences.widths[drag.key]=clamp(drag.start+dx,44,260);
        $('book-scroll').querySelector(`col[data-col="${drag.key}"]`).style.width=preferences.widths[drag.key]+'px';
    }
});
function finishDrag(event) {
    if(!drag)return;
    if(drag.type==='map'&&event.type==='pointerup'){
        const factor=900/Math.max(1,drag.w);
        const dx=event.clientX-drag.x,dy=event.clientY-drag.y;
        if(Math.hypot(dx,dy)>3)moveMap(dx*factor,dy*factor);
    }
    drag=null;
    save();
}
document.addEventListener('pointerup',finishDrag);
document.addEventListener('pointercancel',finishDrag);
window.addEventListener('resize',()=>{layout();uiHeader();});
render({header:true, filters:true});
