import http from 'node:http';
import {readFileSync} from 'node:fs';
import {validate,fixture,assert} from './base/core.mjs';
const modes = new Set(['demo', 'route', 'facility', 'economy', 'design']);
const [first = 'demo', second, ...extra] = process.argv.slice(2);
if (first === '--help') {
 console.log('Usage: node Tools/FreightRD/start.mjs [demo|route|facility|economy|design] [port]');
 process.exit(0);
}
const portOnly = /^\d+$/.test(first);
const kind = portOnly ? 'demo' : first;
const port = Number(portOnly ? first : (second ?? 0));
if (!modes.has(kind) || extra.length || (portOnly && second !== undefined) ||
    !Number.isInteger(port) || port < 0 || port > 65535) {
 console.error('Invalid module or port. Run start.mjs --help for usage.');
 process.exit(2);
}
const fonts = new Set(['IBMPlexSans_400Regular.ttf', 'IBMPlexSans_700Bold.ttf']);
async function run(o){
 const d=validate(o.scenario??fixture());
 if(o.seconds!==undefined)for(const s of d.services)s.seconds=o.seconds;
 validate(d);
 if(kind==='route'){
  const {optimize,insert}=await import('./route/lab.mjs');
  if(o.dynamic&&d.contracts.length>1){
   const snapshot=structuredClone(d),job=snapshot.contracts.pop();
   const delta=insert(snapshot,job,o);
   return {...delta.after,scenario:d,incrementCents:delta.delta};
  }
  return {...optimize(d,o),scenario:d};
 }
 if(kind==='facility'){
  const {queue}=await import('./facility/lab.mjs');
  const x=queue(d,o);return {...x,scenario:{...d,services:x.services}};
 }
 if(kind==='economy'){
  const {region,competition,career,routeStrategy}=await import('./economy/lab.mjs');
  assert(d.network.nodes.length<=12,'Interactive region limited to 12 nodes');
  const strategy=o.plan?routeStrategy(d,o.plan):null;
  const options={...o,doc:d.network,services:d.services,seed:d.seed};
  return {...region(options),career:career(options),competition:competition(o.npc>0,60),strategy,scenario:d};
 }
 if(kind==='demo')return (await import('./demo/lab.mjs')).demo(d,o);
 throw Error('No API');
}
const server=http.createServer(async(req,res)=>{
 const send=(value,type='application/json',status=200)=>{
  res.writeHead(status,{'Content-Type':type,'Cache-Control':'no-store','X-Content-Type-Options':'nosniff'});
  res.end(type==='application/json'?JSON.stringify(value):value);
 };
 try{
  const host='127.0.0.1:'+server.address().port;
  assert(req.headers.host===host&&(!req.headers.origin||req.headers.origin==='http://'+host),'Local only');
  if(req.url==='/run'&&req.method==='POST'){
   assert(req.headers['content-type']==='application/json','JSON only');
   let b='';req.setEncoding('utf8');
   for await(const part of req){b+=part;assert(b.length<2e6,'Too large')}
   return send(await run(JSON.parse(b)));
  }
  if(req.method!=='GET')return send({},undefined,405);
  if(req.url==='/init')return send({kind,scenario:fixture()});
  const path=req.url==='/'?'index.html':req.url.slice(1);
  const font = path.startsWith('assets/') ? path.slice('assets/'.length) : '';
  if(!fonts.has(font) && !/^(index\.html|[a-z]+\.(mjs|css))$/.test(path))return send({},undefined,404);
  const file = fonts.has(font) ? '../FreightMarketUI/assets/' + font : 'design/' + path;
  send(readFileSync(new URL(file,import.meta.url)),{mjs:'text/javascript',css:'text/css',html:'text/html; charset=utf-8',ttf:'font/ttf'}[path.split('.').pop()]);
 }catch(e){send({error:String(e.message).slice(0,160)},undefined,400)}
});
server.listen(port,'127.0.0.1',()=>console.log('http://127.0.0.1:'+server.address().port));
