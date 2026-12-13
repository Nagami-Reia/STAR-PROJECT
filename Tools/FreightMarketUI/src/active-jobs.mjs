import { esc } from './map.mjs';
import { icon } from './symbols.mjs';
import { tr } from './i18n.mjs';

const labels={
    jobs:['Active jobs','进行中的任务'], state:['Status','状态'], next:['Next objective','下一目标'], progress:['Cargo progress','货物进度'],
    clock:['World time','世界时间'], plan:['Operational plan','运输计划'], sequence:['Planned stops','计划停靠点'],
    objectives:['Objectives and evidence','目标与证据'], jobEvents:['Job events','任务事件'],
    snapshot:['Read-only game snapshot','游戏快照 · 只读'], demo:['Read-only example','示例 · 只读'],
    openSample:['Load example','加载示例'], import:['Import jobs snapshot','导入任务快照'],
    empty:['No active jobs in this snapshot.','此快照没有进行中的任务。'],
    select:['Select an active job to see its objectives.','选择任务以查看目标。'],
    invalid:['This file is not a valid version 1 jobs snapshot.','文件不是有效的第 1 版任务快照。'],
    imported:['Snapshot loaded','已加载快照'], waiting:['Awaiting pickup','待提货'], aboard:['Aboard','已装载'], delivered:['Delivered','已交付'],
    pickedUp:['Picked up','已提取'], returned:['Returned','已退回'], deadline:['Delivery deadline','交付截止时间'],
    pickupDeadline:['Pickup deadline','提货截止时间'], slack:['Estimated slack','预计剩余时间'], risk:['Schedule risk','时限风险'],
    priority:['Priority','优先级'], statusFilter:['Filter by status','按状态筛选'], noPlan:['No operational plan in this snapshot.','此快照没有运输计划。'],
    saved:['Saved plan','已保存的计划'], suggested:['Suggested plan','建议路线'], review:['Needs review','需检查'], feasible:['Feasible','可执行'],
    estimate:['Est. arrival','预计到达'], time:['Est. departure','预计离开'], mass:['Payload before → after','载重：到达 → 离开'],
    volume:['Volume before → after','体积：到达 → 离开'], pickup:['Pick up','提货'], deliver:['Deliver','交付'], return:['Return','退回'],
    AwaitingPickup:['Awaiting pickup','待提货'], PartiallyPickedUp:['Partially picked up','部分提货'],
    InTransit:['In transit','运输中'], PartiallyDelivered:['Partially delivered','部分交付'], AwaitingInspection:['Awaiting inspection','待检验'],
    ReadyForSettlement:['Ready for settlement','待结算'], Completed:['Completed','已完成'], Failed:['Failed','失败'],
    Cancelled:['Cancelled','已取消'], RecoveryRequired:['Recovery required','需要处理'],
    TravelToPickup:['Travel to pickup','前往提货点'], PickUpCargo:['Pick up cargo','提取货物'],
    TravelToDestination:['Travel to destination','前往目的地'], DeliverCargo:['Deliver cargo','交付货物'],
    CompleteInspection:['Complete inspection','完成检验'], AwaitSettlement:['Await settlement','等待结算'],
    TravelToReturn:['Travel to return point','前往退货点'], ReturnRejectedCargo:['Return cargo','退回货物'],
    RecoverJob:['Resolve interruption','处理异常'], OnSchedule:['On schedule','按计划进行'], TightSchedule:['Tight schedule','时间紧张'],
    AtRisk:['At risk','有延误风险'], PredictedLate:['Predicted late','预计延误'], Overdue:['Overdue','已超时'], Unknown:['Unknown','未知'],
    Locked:['Locked','待解锁'], Available:['Available','可执行'], Active:['Active','进行中'], Blocked:['Blocked','受阻'],
    DeadlineConflict:['Deadline conflict','时限冲突'], RouteUnreachable:['Route unreachable','路线不可达'],
    jobCreated:['Job created','已创建任务'], cargoPickedUp:['Cargo picked up','货物已提取'],
    cargoDelivered:['Cargo delivered','货物已交付'], cargoReturned:['Cargo returned','货物已退回'],
    cargoRejected:['Cargo rejected','货物被拒收'], cargoDamaged:['Cargo damaged','货物受损'], planChanged:['Plan changed','计划已变更'],
    jobCompleted:['Job completed','任务已完成'], jobFailed:['Job failed','任务失败'], jobCancelled:['Job cancelled','任务已取消'],
    recoveryRequired:['Recovery required','需要处理']
};
const url=new URL(location.href);
let lang=url.searchParams.get('lang')==='zh'?'zh':'en';
const $=id=>document.getElementById(id);
const t=key=>esc(Object.hasOwn(labels,key)?labels[key][lang==='zh'?1:0]:tr(key,lang));
const rows=value=>Array.isArray(value)?value.filter(item=>item&&typeof item==='object'):[];
const number=value=>Number.isFinite(value)?new Intl.NumberFormat(lang,{maximumFractionDigits:2}).format(value):'—';
const clock=value=>{
    if(!Number.isFinite(value)||value<0)return '—';
    const sec=Math.floor(value);const day=Math.floor(sec/86400);
    const time=[Math.floor(sec/3600)%24,Math.floor(sec/60)%60,sec%60].map(n=>String(n).padStart(2,'0')).join(':');
    return day?('+'+day+'d '+time):time;
};
const minutes=value=>Number.isFinite(value)?number(value/60)+' min':'—';
const dot=(value)=>`<span class="pill ${esc(['Overdue','Failed','Blocked'].includes(value)?'withdrawn':['AtRisk','PredictedLate','TightSchedule','RecoveryRequired'].includes(value)?'warning':'compatible')}">${t(value??'Unknown')}</span>`;
const def=(key,value)=>`<dt>${t(key)}</dt><dd>${value??'—'}</dd>`;
const cell=(value)=>`<td>${value}</td>`;
const heading=(key,glyph,right='')=>`<div class="panel-heading"><h2>${icon(glyph)}${t(key)}</h2>${right}</div>`;
let data={jobs:[]}, selected, filter='', mode='demo', loadRevision=0;
document.documentElement.lang=lang==='zh'?'zh-CN':'en';

function install(snapshot,source) {
    if(snapshot?.schemaVersion!==1||!Array.isArray(snapshot.jobs)||snapshot.jobs.some(job=>!job||typeof job.id!=='string'||!job.id)||
        new Set(snapshot.jobs.map(job=>job.id)).size!==snapshot.jobs.length)throw Error('invalid');
    data=snapshot;
    mode=source==='demo'||snapshot.source==='fixture'?'demo':'snapshot';
    show();
}
function show() {
    $('masthead').innerHTML=`<a class="brand" href="./">${icon('brand',34)}<span><strong>STAR-PROJECT</strong><small>${t('terminal')}</small></span></a>
      <div class="ident"><small class="kicker">${t('current')}</small><strong>${esc(data.currentFacility??'—')}</strong></div>
      <div class="head-right"><div class="status-cell time"><span class="kicker">${t('clock')}</span><strong>${clock(data.worldTime)}</strong></div>
      <div class="mode ${mode==='snapshot'?'snapshot':''}">${t(mode)}</div></div>`;
    $('market-nav').innerHTML=`<div class="nav-left"><a href="./">← ${t('title')}</a></div>
      <div class="nav-actions"><button type="button" data-import>${icon('upload')}${t('import')}</button>
      <button type="button" data-demo>${t('openSample')}</button><button type="button" data-lang aria-label="Language / 语言">${lang==='en'?'中文':'EN'}</button></div>`;
    registry();
    plan();
}
function registry() {
    const states=[...new Set(data.jobs.map(job=>job.lifecycle).filter(Boolean))].sort();
    const listed=data.jobs.filter(job=>!filter||job.lifecycle===filter);
    if(!listed.some(job=>job.id===selected))selected=listed[0]?.id;
    const toolbar=`<div class="jobs-toolbar"><select aria-label="${t('statusFilter')}" data-filter><option value="">${t('all')}</option>
      ${states.map(key=>`<option value="${esc(key)}" ${filter===key?'selected':''}>${t(key)}</option>`).join('')}</select></div>`;
    $('jobs-registry').innerHTML=heading('jobs','box',toolbar)+(listed.length?`<div class="jobs-table-wrap"><table><thead><tr>
      ${['contract','state','vehicle','progress','slack'].map(key=>`<th scope="col">${t(key)}</th>`).join('')}</tr></thead><tbody>
      ${listed.map(job=>`<tr class="${selected===job.id?'selected':''}">${cell(`<button type="button" data-select="${esc(job.id)}" aria-pressed="${selected===job.id}">${esc(job.title??job.id)}</button><small>${esc(job.id)}</small>`)}
        ${cell(dot(job.lifecycle))}${cell(esc(job.vehicleId??data.vehicleId??'—'))}
        ${cell(number(job.progress?.delivered)+' / '+number(job.progress?.total))}${cell(minutes(job.slackSeconds))}</tr>`).join('')}
      </tbody></table></div>`:`<p class="jobs-plan-note">${t('empty')}</p>`);
    showInspector(listed.find(job=>job.id===selected));
}
function showInspector(job) {
    if(!job){$('jobs-inspector').innerHTML=heading('next','target')+`<p class="jobs-plan-note">${t('select')}</p>`;return;}
    const next=job.nextAction??{};
    const progress=job.progress??{};
    const warnings=[...new Set([...(Array.isArray(next.blocking)?next.blocking:[]),...(Array.isArray(next.warnings)?next.warnings:[])])];
    $('jobs-inspector').innerHTML=heading('next','target',dot(job.deadlineRisk))+`<div class="jobs-content">
      <div><h3>${next.type?t(next.type):t('missing')}</h3><span class="mono">${esc(next.targetPoint??next.targetNode??'—')}</span></div>
      <dl>${def('vehicle',esc(job.vehicleId??'—'))}${def('waiting',number(progress.waiting))}${def('aboard',number(progress.aboard))}
      ${def('delivered',number(progress.delivered)+' / '+number(progress.total))}${def('returned',number(progress.returned))}
      ${def('pickupDeadline',clock(job.pickupDeadline))}${def('deadline',clock(job.deliveryDeadline))}${def('slack',minutes(job.slackSeconds))}</dl>
      ${warnings.map(warning=>`<p class="warn-box">${t(warning)}</p>`).join('')}
      <details><summary>${t('objectives')}</summary><ol>${rows(job.objectives).map(item=>
        `<li>${t(item.type??'Unknown')} · ${t(item.status??'Unknown')}${item.evidence?` <small class="mono">${esc(item.evidence)}</small>`:''}</li>`).join('')}</ol></details>
      <details><summary>${t('jobEvents')}</summary><ol>${rows(job.events).map(item=>
        `<li><time class="mono">${clock(item.time)}</time> · ${t(item.kind??'Unknown')}</li>`).join('')}</ol></details>
      </div>`;
}
function plan() {
    const value=data.plan;
    const stops=rows(value?.stops);
    $('jobs-plan').innerHTML=heading('plan','arrow',value?dot(value.feasible&&value.complete?'feasible':'review'):'')+
      (value?`<p class="jobs-plan-note">${t(value.saved?'saved':'suggested')} · ${number(value.distanceKm)} km · ${number(Number.isFinite(value.costCents)?value.costCents/100:null)} CR</p>
      ${rows(value.warnings).map(item=>`<p class="warn-box">${esc(item.jobId??'')} · ${t(item.code??'Unknown')}</p>`).join('')}
      ${stops.length?`<div class="jobs-table-wrap"><table><thead><tr>
        ${['sequence','contract','estimate','time','mass','volume','slack'].map(key=>`<th scope="col">${t(key)}</th>`).join('')}</tr></thead><tbody>
        ${stops.map(stop=>`<tr>${cell(esc(stop.node??'—')+` <small>${t(stop.kind??'Unknown')} · ${number(stop.units)}</small>`)}
          ${cell(esc(stop.jobId??'—'))}${cell(clock(stop.arrival))}${cell(clock(stop.departure))}
          ${cell(number(stop.kgBefore)+' → '+number(stop.kgAfter)+' kg')}
          ${cell(number(stop.m3Before)+' → '+number(stop.m3After)+' m³')}${cell(minutes(stop.slackSeconds))}</tr>`).join('')}
        </tbody></table></div>`:''}`:`<p class="jobs-plan-note">${t('noPlan')}</p>`);
}
const notice=key=>{$('announcement').textContent=key?String(labels[key][lang==='zh'?1:0]):'';};
async function demo() {
    const revision=++loadRevision;
    try {
        const response=await fetch(new URL('../fixtures/example-active-jobs.json',import.meta.url));
        if(!response.ok)throw Error('invalid');
        const payload=await response.json();
        if(revision!==loadRevision)return;
        install(payload,'demo');
        notice();
    }catch{if(revision===loadRevision)notice('invalid');}
}
document.addEventListener('click',event=>{
    const button=event.target.closest('button');
    if(!button)return;
    if(button.matches('[data-import]'))$('jobs-file').click();
    else if(button.matches('[data-demo]'))demo();
    else if(button.matches('[data-lang]')){
        lang=lang==='en'?'zh':'en';
        url.searchParams.set('lang',lang);
        history.replaceState(null,'',url);
        document.documentElement.lang=lang==='zh'?'zh-CN':'en';
        notice();
        show();
    }else if(button.dataset.select){
        selected=button.dataset.select;
        registry();
        [...$('jobs-registry').querySelectorAll('[data-select]')].find(item=>item.dataset.select===selected)?.focus();
    }
});
document.addEventListener('change',async event=>{
    const control=event.target;
    if(control.matches('[data-filter]')){
        filter=control.value;
        registry();
        $('jobs-registry').querySelector('[data-filter]').focus();
    }
    else if(control.id==='jobs-file'&&control.files[0]){
        const file=control.files[0],revision=++loadRevision;control.value='';
        try{
            const payload=JSON.parse(await file.text());
            if(revision!==loadRevision)return;
            install(payload,'snapshot');
            notice('imported');
        }catch{if(revision===loadRevision)notice('invalid');}
    }
});
show();
demo();
