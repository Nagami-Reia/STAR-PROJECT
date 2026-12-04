import {test} from 'node:test';
import {spawnSync} from 'node:child_process';
import assert from 'node:assert/strict';
import {fileURLToPath} from 'node:url';
import {readFileSync,mkdtempSync,writeFileSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

const example=JSON.parse(readFileSync(new URL('./fixtures/orbit-request.json',import.meta.url)));
const schema=JSON.parse(readFileSync(new URL('../result-v0.schema.json',import.meta.url)));
const environmentRequest=fileURLToPath(new URL('./fixtures/rotation-environment-request.json',import.meta.url));

test('v0.2 CLI samples the local environment at the requested site and instant',()=>{
    const cli=fileURLToPath(new URL('../cli.mjs',import.meta.url));
    const result=spawnSync(process.execPath,[cli,environmentRequest],{encoding:'utf8'});
    assert.equal(result.status,0,result.stderr);
    const sample=JSON.parse(result.stdout);
    assert.equal(sample.schemaVersion,'0.2');
    assert.equal(sample.bodyId,'1');
    assert.equal(sample.time.elapsedS,26100);
    assert.equal(sample.frames.quaternionOrder,'wxyz');
    assert.equal(sample.illumination.localSolarTimeHours,12);
    assert.equal(sample.illumination.localIncidentFluxWm2,900);
    assert.deepEqual(sample.illumination.site,{latitudeRad:0,longitudeRad:-Math.PI/2});
    assert.equal(sample.provenance.kind,'USER_INPUT');
});
test('CLI solves all declared operations with explicit SI metadata and rejects duplicate numeric/text IDs',t=>{
    const temp=mkdtempSync(join(tmpdir(),'planetary-solver-test-'));
    t.after(()=>rmSync(temp,{recursive:true,force:true}));
    const path=join(temp,'request.json'),cli=fileURLToPath(new URL('../cli.mjs',import.meta.url));
    function execute(input){
        writeFileSync(path,JSON.stringify(input));
        return spawnSync(process.execPath,[cli,path],{encoding:'utf8'});
    }
    const examples=[
        example,
        {...example,operation:'radiative-budget',luminosityW:3.828e26,distanceM:149597870700,bondAlbedo:.3},
        {...example,operation:'hydrostatic-layer',layer:{basePressurePa:101325,baseTemperatureK:288.15,
          lapseKPerM:-.0065,gravityMS2:9.80665,gasConstant:287.05287,deltaAltitudeM:11000}},
        {...example,operation:'thermal-step',column:{surfaceCapacity:2e6,airCapacity:2e5,columnKgM2:200,
          absorptionM2Kg:.004,heatExchange:1.5},state:{surfaceK:260,airK:230},stepS:600,forcing:{absorbedShortwave:225}}
    ];
    assert.deepEqual(examples.map(x=>x.operation),schema.properties.operation.enum);
    for(const input of examples){
        const result=execute(input);
        assert.equal(result.status,0,result.stderr);
        const output=JSON.parse(result.stdout);
        assert.ok(schema.required.every(k=>Object.hasOwn(output,k)));
        assert.equal(output.status,'OK');
        assert.equal(output.units,'SI');
        assert.equal(output.bodyId,'1');
        assert.deepEqual(output.time,input.time);
    }
    const missing=execute({...example,bodyId:'absent'});
    assert.equal(JSON.parse(missing.stdout).status,'MISSING_INPUT');
    assert.equal(JSON.parse(missing.stdout).data,null);
    assert.equal(execute({...example,units:'km/s'}).status,1);
    assert.equal(execute({...example,bodies:[...example.bodies,{id:'1'}]}).status,1);
});
