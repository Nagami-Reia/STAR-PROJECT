import {fixture,validate} from '../base/core.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
const f=fixture();
assert.deepEqual(f,JSON.parse(readFileSync('base/aster.json')));
for(const bad of [d=>d.network.nodes.push(d.network.nodes[0]),d=>d.network.nodes[0].inventory.MEC02=-1,d=>d.vehicle.massKg=0,d=>d.contracts[0].units=NaN,d=>d.contracts[0].cargo='none',d=>d.services[0].included=false,d=>d.ledgerRefs.push({})]){
 const d=fixture();bad(d);assert.throws(()=>validate(d));
}
const t=performance.now();for(let i=0;i<1000;i++)validate(f);
console.log('Shared roundtrip + 7 rejects, 1000 validations ms',performance.now()-t);
const {withNetwork}=await import('../base/core.mjs');
const slim=fixture();slim.contracts.length=1;const subnet=withNetwork(slim,slim.network);
assert.equal(subnet.network.nodes.length,2);assert.equal(subnet.network.edges.length,2);
assert.throws(()=>withNetwork(slim,{schemaVersion:1,nodes:[],edges:[]}));
