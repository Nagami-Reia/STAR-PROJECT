import {fixture,validate} from './core.mjs';
import {writeFileSync} from 'node:fs';
export const str={type:'string',minLength:1}, n={type:'number',minimum:0}, i={type:'integer',minimum:0}, bool={type:'boolean'};
export const obj=properties=>({type:'object',properties,required:Object.keys(properties)}),arr=items=>({type:'array',items});
const node=obj({id:str,type:{enum:['Distribution','Extraction','Processing']},region:i,latitude:{type:'number'},longitude:{type:'number'},landingBerths:i,storagePerCargo:i,inventory:{type:'object',additionalProperties:i}});
const edge=obj({origin:str,destination:str,physicalKm:n,travelSeconds:n,handlingSeconds:n,operatingCostCents:i,manualKm:n,quantumEligible:bool});
const job=obj({contractId:str,cargo:str,units:i,origin:str,destination:str,aboard:i,earliest:n,deadline:n,service:str,returning:bool,dedicated:bool,rewardCents:i,pickupFeesCents:i});
const service=obj({node:str,seconds:n,available:bool,feeCents:i,included:{const:true}});
const input=obj({format:{const:'star.rd/1'},synthetic:{const:true},seed:i,now:n,start:str,network:obj({schemaVersion:{const:1},nodes:arr(node),edges:arr(edge)}),vehicle:obj({id:str,massKg:n,volumeM3:n}),contracts:arr(job),services:arr(service),events:arr(obj({id:str,kind:str,time:n})),ledgerRefs:arr(obj({id:str,contractId:str}))});
const stop=obj({contractId:str,node:str,point:str,kind:{enum:['pickup','deliver','return']},units:i,arrival:n,departure:n,kgAfter:n,m3After:n});
const plan=obj({algorithm:str,seconds:n,km:n,costCents:i,netCents:{type:'integer'},rewardCents:i,emptyRate:n,utilization:n,runtimeMs:n,stops:arr(stop)});
const facility=obj({services:arr(service),receipts:arr(obj({key:str,code:str,posted:{const:false}}))});
const economy=obj({synthetic:{const:true},days:i,shortage:n,runtimeMs:n,conserved:bool});
const design=obj({language:{enum:['en','zh']},screen:str});
const integrated=obj({synthetic:{const:true},plan,facility,demand:arr(obj({node:str,cargo:str,need:i})),impact:arr(obj({node:str,cargo:str,before:i,after:i}))});
for(const [k,v] of Object.entries({input,plan,facility,economy,design,integrated,cargo:obj({id:str,massKg:n,volumeM3:n}),service,stop}))
 writeFileSync(new URL(k+'.schema.json',import.meta.url),JSON.stringify({$schema:'https://json-schema.org/draft/2020-12/schema',...v},null,2));
writeFileSync(new URL('aster.json',import.meta.url),JSON.stringify(validate(fixture()),null,2));
