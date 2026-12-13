import * as ui from '../design/components.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
const t=JSON.parse(readFileSync('design/tokens.json'));
const lum=hex=>hex.match(/../g).slice(0,3).map(x=>parseInt(x,16)/255).map(v=>v<=.04045?v/12.92:((v+.055)/1.055)**2.4).reduce((s,x,i)=>s+x*[.2126,.7152,.0722][i],0);
for(const key of ['ink','secondary-ink','amber','critical','accent','ok']){
 const contrast=(lum(t['--'+key].slice(1))+.05)/(lum(t['--surface'].slice(1))+.05);
 assert(contrast>=4.5,key);console.log(key,contrast.toFixed(2));
}
assert(!ui.table(['<b>'],[['<script>']]).includes('<script>'));
const start=performance.now();
for(let i=0;i<100;i++)ui.table(['a','b'],Array.from({length:1000},(_,i)=>[i,'MEC02']));
console.log('100 x 1000 row serializations ms',performance.now()-start);
