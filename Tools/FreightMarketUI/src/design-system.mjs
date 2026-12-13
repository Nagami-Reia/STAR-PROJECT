import { icon } from './symbols.mjs';
import { esc } from './map.mjs';
import { tr } from './i18n.mjs';

const language=new URLSearchParams(location.search).get('lang')==='zh'?'zh':'en';
const t=key=>esc(tr(key,language));
const label=(en,zh)=>language==='zh'?zh:en;
const caption=(en,zh,markup)=>`<section class="specimen-section"><h2>${label(en,zh)}</h2><div class="specimen-body">${markup}</div></section>`;
const states=['available','compatible','warning','incompatible','expired','withdrawn','assigned','unknown'];
const status=key=>`<span class="pill ${key}">${t(key)}</span>`;
const symbols=keys=>`<div class="specimen-symbols">${keys.map(key=>`<div>${icon(key,22)}${t(key)}</div>`).join('')}</div>`;
const colors=['background','surface','secondary','elevated','line','ink','muted','accent','amber','ok','critical','map'];

document.documentElement.lang=language==='zh'?'zh-CN':'en';
document.getElementById('masthead').innerHTML=`<a class="brand" href="./">${icon('brand',34)}<span><strong>STAR-PROJECT</strong><small>${t('terminal')}</small></span></a>
  <a href="./">← ${t('title')}</a><a href="?lang=${language==='en'?'zh':'en'}">${language==='en'?'中文':'EN'}</a>`;
document.getElementById('examples').innerHTML=`<h1>${t('design')}</h1>
  ${caption('Color and state','颜色与状态',`<div class="swatches">${colors.map(key=>`<div><i style="background:var(--${key})"></i><code>--${key}</code></div>`).join('')}</div>
    <div class="specimen-row">${states.map(status).join('')}</div>`)}
  ${caption('Typography and spacing','字体和间距',`<p class="type-title">${t('inspector')}</p><p>${t('requirements')} · ${t('rationale')}</p>
    <p class="mono">SP-0001 · 08:44:00 · 217.73 CR</p><p class="kicker">${t('destination')}</p>
    <div class="spacing">${[4,8,12,16,20,24].map((n,i)=>`<div><i style="width:var(--s${i+1})"></i><code>${n} px</code></div>`).join('')}</div>`)}
  ${caption('Controls and field states','控件与字段状态',`<div class="specimen-row"><button type="button" class="primary" data-open>${icon('arrow')}${t('preview')}</button>
    <button type="button">${icon('compare')}${t('compare')}</button><button type="button" disabled>${t('unavailable')}</button><button type="button" class="focus-sample">${label('Keyboard focus','键盘焦点')}</button></div>
    <div class="specimen-row"><label class="searchbox">${icon('search')}<input placeholder="${t('searchHint')}" aria-label="${t('search')}"></label>
    <label class="check-row"><input type="checkbox" checked>${t('eligible')}</label><select aria-label="${t('service')}"><option>${t('Standard')}</option><option>${t('Priority')}</option></select></div>
    <div class="warn-box">${t('shortWindow')}</div><div class="warn-box critical">${t('vehicleCapacity')}</div>`)}
  ${caption('Contract row and inspector fields','合同表格与详情字段',`<table class="compare-table"><thead><tr><th>${t('id')}</th><th>${t('cargo')}</th>
    <th>${t('net')} ↑</th><th>${t('eligibility')}</th></tr></thead><tbody><tr><td class="mono">SP-0001</td>
    <td>${t('Mechanical')}</td><td class="mono positive">217.73 CR</td><td>${status('compatible')}</td></tr></tbody></table>
    <dl><dt>${t('availableMass')}</dt><dd class="mono">430 kg</dd><dt>${t('equipment')}</dt><dd>${t('noRequirements')}</dd></dl>`)}
  ${caption('Facility and route symbols','设施与路线符号',`${symbols(['Distribution','Extraction','Processing','Warehouse','Commercial','Residential','Medical','Research','Airport','Orbital','Transfer','Service'])}
    <div class="map-legend"><span><i></i>${t('loaded')}</span><span><i class="empty"></i>${t('emptyLeg')}</span><span><i class="return"></i>${t('returnLeg')}</span>
    <span><i class="unavailable"></i>${t('unavailableLeg')}</span><span><i class="planned"></i>${t('scheduledLeg')}</span></div>`)}
  ${caption('Cargo symbols','货物符号',symbols(['Postal','Food','Consumer goods','Industrial materials','Mechanical','Electronics','Medical','Scientific','Energy','Infrastructure']))}
  ${caption('Empty, loading, and error states','空、加载与错误状态',`<div class="specimen-row status-samples">
    <span>${icon('box')}${t('noMarket')}</span><span>${icon('clock')}${t('loading')}</span><span class="negative">${icon('close')}${t('snapshotInvalid')}</span></div>`)}`;
const dialog=document.getElementById('sample-dialog');
dialog.setAttribute('aria-label',tr('preview',language));
dialog.querySelector('.dialog-body').innerHTML=`<h3>${t('preview')}</h3><p>${t('previewFixture')}</p><form method="dialog"><button>${t('close')}</button></form>`;
document.querySelector('[data-open]').addEventListener('click',()=>dialog.showModal());
