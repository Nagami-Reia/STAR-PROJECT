import { glyphs, icon } from './symbols.mjs';

export const esc = value => String(value ?? '').replace(/[&<>"']/g, c => ({
    '&':'&amp;', '<':'&lt;', '>':'&gt;', '"':'&quot;', "'":'&#39;'
})[c]);
export const wrap = lon => ((lon + 180) % 360 + 360) % 360 - 180;
const canPlot = node => Number.isFinite(node?.longitude) && Number.isFinite(node?.latitude) && Math.abs(node.latitude) <= 90;

function geography(points) {
    if (!points.length) return [0,0,180];
    const anchor = points[0].longitude;
    const longitude = points.map(node => anchor + wrap(node.longitude-anchor));
    const latitude = points.map(node=>node.latitude);
    const left = Math.min(...longitude), right = Math.max(...longitude);
    const low = Math.min(...latitude), high = Math.max(...latitude);
    return [(left+right)/2,(low+high)/2,Math.max(14,(right-left)*1.3,(high-low)*2.65)];
}

export function geographicLine(from, to, origin, samples = 26) {
    const radius = Math.PI / 180;
    const vector = ({longitude,latitude}) => [Math.cos(latitude*radius)*Math.cos(longitude*radius),
        Math.cos(latitude*radius)*Math.sin(longitude*radius),Math.sin(latitude*radius)];
    const a=vector(from), b=vector(to);
    const angle=Math.acos(Math.max(-1,Math.min(1,a.reduce((sum,v,i)=>sum+v*b[i],0))));
    const arcs=[[]];
    let last;
    for(let i=0;i<=samples;i++){
        const t=i/samples;
        let lon, lat;
        if(Math.abs(Math.sin(angle))<1e-8){
            lon=from.longitude+wrap(to.longitude-from.longitude)*t;
            lat=from.latitude+(to.latitude-from.latitude)*t;
        }else{
            const v=a.map((p,j)=>p*Math.sin(angle*(1-t))+b[j]*Math.sin(angle*t));
            lon=Math.atan2(v[1],v[0])/radius;lat=Math.atan2(v[2],Math.hypot(v[0],v[1]))/radius;
        }
        const offset=wrap(lon-origin);
        if(last!==undefined&&Math.abs(offset-last)>180) arcs.push([]);
        arcs.at(-1).push([origin+offset,lat]);
        last=offset;
    }
    return arcs;
}

function terrain() {
    // Abstract survey contours for the explicitly labelled fixture map.
    return [[345,145,145,85],[722,246,198,98],[513,35,162,100],[32,263,220,150]].map(([x,y,a,b],patch)=>
        Array.from({length:15},(_,j)=>{
            const f=.28+j*.065;
            const points=Array.from({length:49},(_,k)=>{
                const t=k*Math.PI/24;
                const wave=1+.09*Math.sin(t*5+patch)+.07*Math.cos(t*7+j*.2)+.08*Math.sin(t*3);
                return [x+a*f*wave*Math.cos(t),y+b*f*wave*Math.sin(t)+Math.cos(t*2)*f*15];
            });
            return `<path class="contour" d="M${points.map(([u,v])=>`${u.toFixed(1)},${v.toFixed(1)}`).join('L')}Z"/>`;
        }).join('')).join('');
}
const fixtureRelief = terrain();

export function drawMap(market, offer, settings, t, lang) {
    const aim=market.facilities[market.currentFacility], from=market.facilities[offer?.origin], to=market.facilities[offer?.destination];
    const valid=Object.values(market.facilities).filter(canPlot);
    const shown=valid.filter(node=>settings.scope==='network'||!aim||node.region===aim.region);
    const endpoints=[aim,from,to,market.player].filter(canPlot);
    const seed=settings.map.fit==='route'&&endpoints.length?endpoints:[...shown,...endpoints];
    const [lon,lat,base]=geography(seed);
    const settingsMap=settings.map;
    const width=900,height=340, span=base/settingsMap.zoom, step=width/span;
    const project=(x,y)=>[width/2+(x-lon)*step+settingsMap.x,height/2-(y-lat)*step+settingsMap.y];
    const point=node=>project(lon+wrap(node.longitude-lon),node.latitude);
    let grid='';
    const increment=span>140?30:span>60?15:span>25?5:2;
    for(let x=Math.floor((lon-span)/increment)*increment;x<=lon+span;x+=increment){
        const [px]=project(x,0);
        if(px<4||px>width-4) continue;
        grid+=`<path class="gridline" d="M${px} 0v${height}"/><text class="gridtext" x="${px+4}" y="15">${Math.abs(wrap(x))}°${wrap(x)<0?'W':'E'}</text>`;
    }
    for(let y=-90;y<=90;y+=increment){
        const py=project(0,y)[1];
        if(py<18||py>height-2)continue;
        grid+=`<path class="gridline" d="M0 ${py}h${width}"/><text class="gridtext" x="6" y="${py-4}">${Math.abs(y)}°${y<0?'S':'N'}</text>`;
    }
    const route=(a,b,style)=>{
        if(!canPlot(a)||!canPlot(b)||a===b)return '';
        return geographicLine(a,b,lon).filter(arc=>arc.length>1).map(arc=>`<path class="leg ${style}" d="M${arc.map(pair=>project(...pair).map(x=>x.toFixed(1)).join(',')).join('L')}"/>`).join('');
    };
    let routes='';
    if(settingsMap.routes){
        routes=route(market.player??aim,from,'empty')+route(from,to,offer?.status==='available'?'loaded':'unavailable');
        if(offer?.returnOrigin)routes+=route(to,market.facilities[offer.returnDestination??market.currentFacility],'return');
        if(market.plannedRoute?.length>1)
            for(let i=1;i<market.plannedRoute.length;i++)routes+=route(market.facilities[market.plannedRoute[i-1]],market.facilities[market.plannedRoute[i]],'planned');
        if(canPlot(from)&&canPlot(to)&&Number.isFinite(offer?.distanceKm)){
            const mid=geographicLine(from,to,lon).flat()[13];
            if(mid){
                const [x,y]=project(...mid);
                routes+=`<g transform="translate(${x},${y-15})"><rect class="distanceLabel" x="-29" y="-8" width="58" height="17"/><text class="distanceText" text-anchor="middle" y="4">${Math.round(offer.distanceKm)} km</text></g>`;
            }
        }
    }
    let markers='';
    const nodes=[...new Set([...shown,from,to].filter(canPlot))];
    for(const node of nodes){
        const key=node===from||node===to||node===aim;
        if(!settingsMap.facilities&&!key)continue;
        const [x,y]=point(node);
        if(x<-10||x>width+10||y<-10||y>height+10)continue;
        const tone=node===from?' pickup':node===to?' drop':node===aim?' current':'';
        const label=lang==='zh'&&node.zh?node.zh:node.short??node.name??node.id;
        markers+=`<g class="facility${tone}" tabindex="0" role="button" aria-label="${esc(label)}" data-facility="${esc(node.id)}" transform="translate(${x},${y})">
          <title>${esc(label)} · ${esc(node.id)} · ${esc(t(node.type))}</title>
          <rect x="-8" y="-8" width="16" height="16"/><path transform="translate(-6,-6) scale(.5)" d="${Object.hasOwn(glyphs,node.type)?glyphs[node.type]:glyphs.box}"/>
          ${key||settingsMap.labels!==false?`<text x="12" y="4">${esc(label)}</text>`:''}</g>`;
    }
    for(const [item,key] of [[market.player,'here'],[market.vesselPosition,'ownShip']]){
        if(!canPlot(item))continue;
        const [x,y]=point(item);
        markers+=`<g class="vesselPoint" transform="translate(${x},${y})"><title>${t(key)}</title><circle r="8"/><path d="M0-5l4 9-4-2-4 2z"/></g>`;
    }
    return `<div class="map-body">
      <svg id="chart" role="group" aria-label="${t('routeMap')}" tabindex="0" viewBox="0 0 ${width} ${height}" preserveAspectRatio="xMidYMid slice">
        <rect class="map-fill" width="${width}" height="${height}"/>
        ${market.mode==='fixture'?fixtureRelief:''}${grid}${routes}${markers}
        <g transform="translate(866,28)" class="compass"><text text-anchor="middle" y="-3">${t('north')}</text><path d="M0 4l5 13-5-3-5 3z"/></g>
      </svg>
      ${valid.length?'':`<div class="map-no-data">${t('noMap')}</div>`}
      <div class="map-tools" aria-label="${t('mapLegend')}">
        <button data-zoom="1.25" title="${t('zoomIn')}" aria-label="${t('zoomIn')}">${icon('plus')}</button>
        <button data-zoom=".8" title="${t('zoomOut')}" aria-label="${t('zoomOut')}">${icon('minus')}</button>
        <button data-action="fit" title="${t('fit')}" aria-label="${t('fit')}">${icon('fit')}</button>
      </div>
      <div class="map-mode mono">${market.mode==='fixture'?t('schematic'):t('snapshot')}</div>
    </div>`;
}
