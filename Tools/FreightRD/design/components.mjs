export const esc=x=>String(x??'—').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
export const btn=(id,text,cls='')=>'<button type="button" id="'+esc(id)+'" class="'+esc(cls)+'">'+esc(text)+'</button>';
export const pill=(text,state='compatible')=>'<span class="pill '+esc(state)+'">'+esc(text)+'</span>';
export const notice=(text,state='warning')=>'<p role="status" class="notice '+esc(state)+'">'+esc(text)+'</p>';
export const card=(name,value,hint)=>'<article><small>'+esc(name)+'</small><b>'+esc(value)+'</b><span>'+esc(hint)+'</span></article>';
export const stats=values=>'<div class="stats">'+values.map(x=>card(...x)).join('')+'</div>';
export const table=(heads,rows)=>'<div class="scroll" tabindex="0"><table><thead><tr>'+heads.map(s=>'<th>'+esc(s)+'</th>').join('')+'</tr></thead><tbody>'+rows.map(row=>'<tr>'+row.map(v=>'<td>'+esc(v)+'</td>').join('')+'</tr>').join('')+'</tbody></table></div>';
export const gauge=(label,n,max)=>'<label class="gauge">'+esc(label)+'<meter min="0" max="'+Number(max)+'" value="'+Number(n)+'"></meter><output>'+esc(n)+' / '+esc(max)+'</output></label>';
export function bars(rows){
 const max=Math.max(1,...rows.map(r=>Math.abs(r[1])));
 return '<div class="bars">'+rows.map(([label,v])=>'<div><span>'+esc(label)+'</span><div><i style="width:'+100*Math.abs(v)/max+'%"></i></div><b>'+esc(v)+'</b></div>').join('')+'</div>';
}
export const route=stops=>'<ol class="rail">'+stops.map((s,i)=>'<li><small>'+String(i+1).padStart(2,'0')+' / '+esc(s.kind)+'</small><b>'+esc(s.node)+'</b><span>'+esc(s.contractId)+' · '+esc(s.departure)+' s</span></li>').join('')+'</ol>';
export const control=(name,label,values)=>'<label>'+esc(label)+'<select id="'+esc(name)+'">'+values.map(x=>'<option value="'+esc(x[0])+'">'+esc(x[1])+'</option>').join('')+'</select></label>';
export const field=(name,label,value,min=0,max=100000)=>'<label>'+esc(label)+'<input type="number" step="any" min="'+min+'" max="'+max+'" value="'+value+'" id="'+esc(name)+'"></label>';
export const section=(title,body)=>'<section><h2>'+esc(title)+'</h2>'+body+'</section>';
export function line(rows){
 const max=Math.max(1,...rows.map(r=>r.need));
 return '<svg viewBox="0 0 800 115" role="img" aria-label="Demand by day"><polyline fill="none" stroke="currentColor" stroke-width="2" points="'+rows.map(r=>[790*r.day/rows.at(-1).day+5,110-r.need/max*100].join(',')).join(' ')+'"/></svg>';
}
