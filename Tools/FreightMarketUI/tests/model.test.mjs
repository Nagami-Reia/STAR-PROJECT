import {test} from 'node:test';
import assert from 'node:assert/strict';
import {applyEvent, getOffer, importSnapshot, queryOffers, readSnapshot, requestAssignment, loadPreferences, savePreferences} from '../src/market.mjs';
import {fixtureTime, makeFixture, scenarios} from '../src/fixture.mjs';
import {geographicLine} from '../src/map.mjs';

const board = () => readSnapshot(makeFixture(), 'fixture');
test('the 12 boards are deterministic and the large boards have unique offers', () => {
    assert.equal(scenarios.length,12);
    for(const key of scenarios)assert.deepEqual(makeFixture(key),makeFixture(key));
    for(const n of [100,1000])assert.equal(queryOffers(readSnapshot(makeFixture(String(n))),{scope:'network'}).count,n);
});
test('search, sort, compatibility, scope and ranges combine', () => {
    const market=board();
    const local=queryOffers(market,{scope:'local',filters:{eligible:true,rewardMin:300},sort:'netCents',order:'desc'});
    assert.ok(local.count>1);
    assert.ok(local.rows.every(item=>item.origin==='RF-01'&&item.rewardCents>=30000&&item.eligibility!=='incompatible'));
    assert.ok(local.rows.every((item,i)=>i===0||item.netCents<=local.rows[i-1].netCents));
    assert.deepEqual(queryOffers(market,{filters:{search:'工业工具'},scope:'network'}).rows.map(item=>item.cargoId),
        ['MEC02','MEC02','MEC02']);
});
test('versioned acceptance, lifecycle and retry respect the source adapter', () => {
    const market=board(),id='SP-0001',request={id,quoteVersion:2,contractVersion:1};
    const updated=applyEvent(market,{sequence:1,id,type:'revised',offer:{quoteVersion:3}});
    assert.equal(requestAssignment(updated,request).outcome,'outdatedQuote');
    assert.equal(requestAssignment(readSnapshot(makeFixture()),request).outcome,'previewOnly');
    const result=requestAssignment(market,request);
    assert.equal(result.outcome,'simulated');
    assert.equal(getOffer(result.market,id).status,'assigned');
    assert.equal(getOffer(market,id).status,'available');
    const disconnected=applyEvent(market,{sequence:8,type:'disconnected'});
    assert.equal(requestAssignment(disconnected,request).outcome,'disconnected');
    assert.equal(applyEvent(disconnected,{sequence:7,type:'restored'}),disconnected);
    assert.equal(applyEvent(disconnected,{sequence:9,type:'restored'}).connection,'fixture');
    const expired=applyEvent(market,{sequence:1,type:'clockEvent',time:fixtureTime+4000});
    assert.equal(getOffer(expired,id).status,'expired');
});
test('snapshot refresh preserves vanished contract context and sanitizes missing fields', () => {
    const copy=readSnapshot(makeFixture());
    const next=importSnapshot({schemaVersion:1,offers:[{id:'__proto__'}],
        events:[{id:'SP-0001',type:'withdrawn',reason:'worldConditionsChanged'}]},copy);
    assert.equal(getOffer(next,'SP-0001').reason,'worldConditionsChanged');
    assert.equal(getOffer(next,'__proto__').eligibility,'unknown');
    assert.throws(()=>readSnapshot({schemaVersion:2,offers:[]}),/snapshotInvalid/);
    assert.throws(()=>readSnapshot({schemaVersion:1,offers:[{id:'X'},{id:'X'}]}),/snapshotInvalid/);
});
test('dateline routes use the short arc and split at the view boundary', () => {
    const start={longitude:179,latitude:10}, end={longitude:-179,latitude:10};
    const arcs=geographicLine(start,end,0);
    assert.equal(arcs.length,2);
    assert.equal(geographicLine(start,end,180).length,1);
    assert.ok(geographicLine(start,end,180).flat().every(([longitude])=>Math.abs(longitude-180)<=1.00001));
});
test('view preferences survive a reload', () => {
    let value;
    const storage={getItem:()=>value,setItem:(_,stored)=>{value=stored}};
    const settings=loadPreferences(storage);
    settings.language='zh';settings.map.zoom=2;settings.compare=['SP-0001'];
    savePreferences(storage,settings);
    assert.deepEqual(loadPreferences(storage),settings);
});
