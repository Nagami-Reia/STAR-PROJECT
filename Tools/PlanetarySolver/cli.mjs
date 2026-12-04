import {readFile} from 'node:fs/promises';
import {createEphemeris,createThermalColumn,radiativeBudget,hydrostaticLayer,sampleRotationEnvironment} from './src/index.mjs';

const requestPath=process.argv[2];
if(!requestPath){
    console.error('Usage: node cli.mjs REQUEST.json');
    process.exitCode=2;
} else {
    try {
        const input=JSON.parse(await readFile(requestPath,'utf8'));
        const reply=input.schemaVersion==='0.2'?solveEnvironment(input):solveLegacy(input);
        console.log(JSON.stringify(reply,null,2));
    } catch (error) {
        console.error(error.message);
        process.exitCode=1;
    }
}

function solveEnvironment(input) {
    if(input.units!=='SI'||input.operation!=='rotation-environment')
        throw new RangeError('Invalid v0.2 request metadata');
    const {configurationId,bodyId,time,rotation,boundary,site}=input;
    return sampleRotationEnvironment({configurationId,bodyId,time,rotation,boundary,site,
        provenance:{kind:'USER_INPUT',source:requestPath}});
}

function solveLegacy(input) {
    const {schemaVersion,operation,configurationId,bodyId,time,frame}=input;
    if(input.units!=='SI'||schemaVersion!=='0.1'||typeof configurationId!=='string'||!configurationId||
        typeof bodyId!=='string'||!bodyId||
        !time||typeof time.epochId!=='string'||!time.epochId||!Number.isFinite(time.elapsedS)||
        !['TAI','TDB','MODEL'].includes(time.scale)||typeof frame!=='string'||!frame)
        throw new RangeError('Invalid request metadata');
    let data;
    switch(operation){
        case 'body-state': {
            const normalize=id=>{
                if(typeof id==='string'&&id||Number.isSafeInteger(id)) return String(id);
                throw new RangeError('Invalid body ID');
            };
            const bodies=input.bodies.map(body=>({...body,id:normalize(body.id),
                parentId:body.parentId==null?null:normalize(body.parentId)}));
            const state=createEphemeris({[configurationId]:bodies}).state(configurationId,bodyId,time.elapsedS);
            data=state?{positionM:state.p,velocityMS:state.v,periodS:state.period}:null;
            break;
        }
        case 'radiative-budget':
            data=radiativeBudget(input.luminosityW,input.distanceM,input.bondAlbedo);
            break;
        case 'hydrostatic-layer':
            data=hydrostaticLayer(input.layer);
            break;
        case 'thermal-step':
            data=createThermalColumn(input.column).step(input.state,time.elapsedS,input.stepS,()=>input.forcing);
            break;
        default:
            throw new RangeError('Unsupported operation');
    }
    return {schemaVersion,solver:{version:'0.2.0',model:operation,level:operation==='thermal-step'?'L1':'L0'},
        configurationId,bodyId,time,frame,units:'SI',operation,status:data?'OK':'MISSING_INPUT',data,
        diagnostics:{convergence:'NOT_APPLICABLE',error:null,warnings:operation==='thermal-step'?['Fixed step. Verify temporal convergence for the supplied case.']:[],
        assumptions:['Timescale, epoch and frame describe the supplied inputs; no conversion is applied.']},
        provenance:{kind:'SOLVER',source:requestPath}};
}
