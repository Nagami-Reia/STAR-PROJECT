import {btn,notice,stats,control,table,pill,gauge,bars,route,section} from './components.mjs';
export function gallery($){
 let lang='en',screen=0,state='ready',reverse=false;
 const t=(a,b)=>lang==='en'?a:b;
 function draw(){
  document.documentElement.lang=lang;
  $('title').textContent=t('Interface catalogue','界面组件库');
  $('flag').textContent=t('SYNTHETIC / OFFLINE','合成数据 / 离线');
  $('foot').textContent=t('DISPLAY ONLY / NO LEDGER WRITES','仅展示 / 不写入账本');
  $('tools').innerHTML=btn('language',t('中文','English'))+btn('inspect',t('Inspect component','查看组件'),'primary');
  const names=t(['Navigation','Missions','Facilities','Economy','Vessel'],['导航','任务','设施','经济','飞船']);
  $('controls').innerHTML='<nav>'+names.map((n,i)=>btn('tab'+i,n,i===screen?'primary':'')).join('')+'</nav><fieldset>'+
   control('state',t('State','状态'),[['ready',t('Ready','可用')],['loading',t('Loading','加载中')],['empty',t('Empty','无数据')],['stale',t('Stale','数据已过期')],['denied',t('Denied','拒绝')],['error',t('Error','错误')]])+
   '<label>'+t('Filter rows','筛选行')+'<input id="filter" type="search"></label>'+btn('sort',t('Reverse rows','反转行序'))+'</fieldset>';
  $('state').value=state;
  const rows=[['SP-0001','MEC02','60 kg','RF-01'],['LAB-01','FOD01','40 kg','TEST-PLANT']];
  const actions=t(['Set manual waypoint','Track shipment','Join queue','Compare strategies','Check volume'],['手动设置航点','追踪货物','加入队列','对比策略','检查体积']);
  const examples=[
    route([{kind:t('Pickup','取货'),node:'RF-01',contractId:'SP-0001',departure:66},{kind:t('Delivery','送达'),node:'R01-D1-S001',contractId:'SP-0001',departure:486}]),
    stats([['SP-0001','MEC02',t('Deadline approaching','即将到期')]])+pill(t('At risk','超期风险'),'warning'),
    table([t('Bay','装卸位'),t('Status','状态'),t('Wait','等待')],[['01',t('Occupied','已占用'),'66 s']]),
    bars([[t('Group','批量'),3912],[t('Express','快运'),2040]])+notice(t('Illustrative CR/h · uncertain forecast','示例 CR/h · 预测存在不确定性')),
    gauge(t('Mass · kg','质量 · kg'),60,750)+gauge(t('Volume · m³','体积 · m³'),4,4)];
  $('view').innerHTML=(state==='ready'?section(names[screen],examples[screen]+btn('operate',actions[screen],'primary')):
   notice($('state').selectedOptions[0].textContent,state==='error'||state==='denied'?'error':'warning'))+
   section(t('Cargo manifest','货物清单'),table([t('Contract','合同'),t('Cargo','货物'),t('Mass','质量'),t('Facility','设施')],state==='empty'?[]:reverse?rows.reverse():rows))+
   section(t('Type & state tokens','字体与状态标记'),'<div class="line"><b>IBM Plex Sans　/　Aa 123</b><span class="mono">217.73 CR　08:44:00</span>'+pill(t('Available','可用'))+pill(t('Blocked','受限'),'incompatible')+'</div>');
  $('language').onclick=()=>{lang=t('zh','en');draw();$('language').focus()};
  names.forEach((_,i)=>$('tab'+i).onclick=()=>{screen=i;draw();$('tab'+i).focus()});
  $('state').onchange=e=>{state=e.target.value;draw();$('state').focus()};
  $('sort').onclick=()=>{reverse=!reverse;draw();$('sort').focus()};
  $('filter').oninput=e=>document.querySelectorAll('tbody tr').forEach(r=>r.hidden=!r.textContent.toLowerCase().includes(e.target.value.toLowerCase()));
  const open=(name,message)=>{
   $('dialogTitle').textContent=name;$('dialogBody').textContent=message;$('modal').showModal();
  };
  $('inspect').onclick=()=>open(names[screen],t('Select a state. Tab moves focus. Escape returns to the trigger.','选择状态。Tab 切换焦点。Escape 返回触发控件。'));
  if($('operate'))$('operate').onclick=()=>open(actions[screen],t(['Manual target has priority.','Tracking SP-0001 · 300 s margin.','Position 2 · 66 s wait.','Group leads by 1,872 CR/h in this example.','No remaining volume.'],['手动航点优先。','追踪 SP-0001 · 剩余 300 秒。','排队第 2 位 · 等待 66 秒。','示例中批量运输每小时多 1872 CR。','剩余体积为零。'])[screen]);
 }
 draw();
}
