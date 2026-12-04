import {test} from 'node:test';
import assert from 'node:assert/strict';
import {PlanetarySimulation} from '../src/index.mjs';

test('coincident modules honour dependencies before priority',()=>{
    const sim=new PlanetarySimulation({modules:[
        {id:'reader',intervalS:1,priority:-10,requires:['data.value'],owns:['observed'],
            update:({state})=>state.write('observed',state.read('data').value)},
        {id:'producer',intervalS:1,priority:20,produces:['data'],
            update:({timeS,state})=>state.write('data',{value:timeS})}
    ]});
    assert.equal(sim.advance(1).observed,1);
    assert.deepEqual(sim.diagnostics.map(item=>item.moduleId),['producer','reader']);
});

test('advance rolls back earlier ticks, module state, scheduler and diagnostics when a later tick throws',()=>{
    let activeFailure=true,internal=0;
    const sim=new PlanetarySimulation({initialState:{count:0},modules:[
        {id:'counter',intervalS:1,owns:['count'],serialize:()=>internal,restore:value=>{internal=value;},
            update:({state})=>{internal++;state.write('count',internal);}},
        {id:'validator',intervalS:1,requires:['count'],
            update:({timeS})=>{if(activeFailure&&timeS===3)throw new Error('injected failure');}}
    ]});
    sim.advance(1);
    const saved=sim.snapshot();
    const diagnostics=[...sim.diagnostics];
    assert.throws(()=>sim.advance(3),/injected failure/);
    assert.deepEqual(sim.snapshot(),saved);
    assert.deepEqual(sim.diagnostics,diagnostics);
    activeFailure=false;
    assert.equal(sim.advance(3).count,4);
    assert.equal(sim.clock.elapsedS,4);
});

test('invalid or rejected snapshot leaves all simulation state at the previous checkpoint',()=>{
    let internal=1;
    const sim=new PlanetarySimulation({modules:[{
        id:'counter',intervalS:1,update:()=>{internal++;},serialize:()=>internal,
        restore:value=>{internal=value;if(value===99)throw new Error('invalid private state');}
    }]});
    sim.advance(2);
    const good=sim.snapshot();
    assert.throws(()=>sim.restore({...good,clock:{...good.clock,elapsedS:99}}),/scheduler snapshot/);
    assert.throws(()=>sim.restore({...good,modules:{counter:99}}),/invalid private state/);
    assert.deepEqual(sim.snapshot(),good);
    const {schedulerGrid,...legacy}=good;
    assert.equal(sim.restore(legacy).snapshot().scheduler.counter,3);
    sim.advance(1);
    assert.equal(internal,4);
});

test('fractional cadence reaches the boundary without accumulated drift and replays after restore',()=>{
    const make=()=>new PlanetarySimulation({initialState:{count:0},modules:[{
        id:'cadence',intervalS:0.1,owns:['count'],update:({state})=>state.mutate('count',count=>count+1)
    }]});
    const full=make();
    assert.equal(full.advance(1000).count,10000);
    const split=make();
    split.advance(531.03);
    const replay=make().restore(split.snapshot());
    replay.advance(1000-531.03);
    assert.deepEqual(replay.snapshot(),full.snapshot());
});

test('a faster consumer with an unseeded input fails without publishing a partial tick',()=>{
    const sim=new PlanetarySimulation({modules:[
        {id:'source',intervalS:2,owns:['source'],update:({state})=>state.write('source',1)},
        {id:'consumer',intervalS:1,requires:['source'],update:()=>{}}
    ]});
    const initial=sim.snapshot();
    assert.throws(()=>sim.advance(1),/input source is not available/);
    assert.deepEqual(sim.snapshot(),initial);
});
