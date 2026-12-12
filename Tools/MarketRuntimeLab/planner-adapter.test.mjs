import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {createFixture} from './fixtures.mjs';
import {createPlannerPublisher} from './planner-adapter.mjs';

const plan={planningId:'FR/DEMO-HUB/1/0',serviceType:'Standard',quantity:4,shipmentSize:'Small',
    demandId:'stock/DEMO-MINE/MEC02',sourceType:'InventoryResupply',worldStateVersion:1,cargoId:'MEC02',
    originNodeId:'DEMO-HUB',destinationNodeId:'DEMO-MINE',outstandingBefore:9,originAvailableBefore:7};
const schema2={schemaVersion:2,kind:'shipmentPlans',marketEpoch:1,diagnostics:{reason:'Generated'},plans:[plan]};
const {planningId,...fields}=plan;
const schema1={schemaVersion:1,marketEpoch:1,offers:[{...fields,contractId:planningId}]};

function makePublisher(fixture, options={}){
    return createPlannerPublisher({market:fixture.market,
        resolvePlan:row=>row.demandId===plan.demandId&&row.cargoId==='MEC02'&&row.originNodeId==='DEMO-HUB'&&
            row.destinationNodeId==='DEMO-MINE'?{demandId:'supply',cargoId:'water',originNodeId:'hub',
                destinationNodeId:'mine',transportMode:'Atmospheric'}:null,
        quote:(_plan,_candidate,{worldTime})=>({quotedReward:120,referenceCost:30,difficulty:1,expiresAt:worldTime+900}),
        ...options});
}

test('planner schema versions retain plan provenance and receive distinct market identities after restore',()=>{
    const fixture=createFixture('normal',{autoGenerate:false});
    const publisher=makePublisher(fixture);
    const first=publisher.publish(schema1);
    assert.equal(first.published,1);
    assert.equal(first.results[0].offer.contractId,'FMR/1');
    assert.equal(first.results[0].offer.planningId,planningId);
    assert.equal(first.results[0].offer.quotedReward,120);
    assert.equal(fixture.market.getSupplyExposure('hub','water'),4);
    assert.equal(fixture.authority.available('hub','water'),180);

    const restored=createFixture('normal',{snapshot:JSON.parse(JSON.stringify(fixture.save()))});
    const restoredPublisher=makePublisher(restored,{snapshot:publisher.save()});
    const second=restoredPublisher.publish(schema2);
    assert.equal(second.published,1);
    assert.equal(second.results[0].offer.contractId,'FMR/2');
    assert.equal(restored.market.getSupplyExposure('hub','water'),8);
});

test('unresolved plans and unapproved quotations leave IDs and economy unchanged',()=>{
    const fixture=createFixture('normal',{autoGenerate:false});
    const publisher=makePublisher(fixture,{quote:()=>({success:false,reason:'QuoteAuthorityUnavailable'})});
    const missingMapping={...schema2,plans:[{...plan,destinationNodeId:'UNKNOWN'}]};
    assert.equal(publisher.publish(missingMapping).results[0].reason,'UnresolvedPlan');
    assert.equal(publisher.publish(schema2).results[0].reason,'QuoteAuthorityUnavailable');
    assert.equal(publisher.save().nextSerial,1);
    assert.equal(fixture.market.getSupplyExposure('hub','water'),0);
});

if(process.env.STAR_PLANNER_BATCH){
    test('the C++ planner batch reaches the registry with conserved exposure',()=>{
        const batch=JSON.parse(readFileSync(process.env.STAR_PLANNER_BATCH,'utf8').replace(/^\uFEFF/,''));
        const fixture=createFixture('normal',{autoGenerate:false});
        const result=makePublisher(fixture).publish(batch);
        const packages=batch.plans.reduce((sum,row)=>sum+row.quantity,0);
        assert.ok(result.published>0);
        assert.equal(result.published,batch.plans.length);
        assert.equal(fixture.market.getSupplyExposure('hub','water'),packages);
        assert.equal(fixture.authority.available('hub','water'),180);
    });
}
