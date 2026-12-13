import {Scheduler} from './scheduler.mjs';

const clone=structuredClone;
const key=(a,b)=>JSON.stringify([a,b]);
const integer=(n,min=0)=>Number.isSafeInteger(n)&&n>=min;
const id=s=>typeof s==='string'&&s.trim().length>0;
const price=n=>Number.isFinite(n)&&n>=0;
const fail=(reason,details)=>({success:false,reason,...(details===undefined?{}:{details})});
const assigned=s=>s==='AssignedToNPC'||s==='AssignedToPlayer';
const visible=s=>s==='Available';
const allocated=s=>visible(s);
const match=(candidate,expected)=>expected==null||candidate===expected;
const defaults={version:1,reviewSeconds:300,historySeconds:604800,eventLimit:3000,
    minDisplaySeconds:600,npc:true,npcWindowSeconds:3600,seed:1};
const terms=['demandId','originNodeId','destinationNodeId','cargoLines','serviceType','difficulty','transportMode','expiresAt'];
const cargoAmount=(lines,list)=>list?.find(line=>line.cargoId===lines)?.quantity??0;
const addIndex=(map,k,id)=>{
    if(!map.has(k))map.set(k,new Set());
    map.get(k).add(id);
};
const removeIndex=(map,k,id)=>{
    const bucket=map.get(k);
    bucket?.delete(id);
    if(bucket?.size===0)map.delete(k);
};

function validQuote(offer){
    return price(offer.quotedReward)&&offer.quotedReward>0&&price(offer.referenceCost);
}

export class ContractMarket {
    #authority; #generator; #config; #now; #version=0; #seq=0; #rng; #queue=new Scheduler();
    #offers=new Map(); #used=new Set(); #requests=new Map(); #requestKeysByOffer=new Map(); #pending=new Map(); #archives=new Map();
    #byDemand=new Map(); #byOrigin=new Map(); #byDestination=new Map(); #active=new Set();
    #offered=new Map(); #exposure=new Map(); #metrics={}; #logs=[]; #history=new Map();
    #rejections={}; #lifetime=0; #terminalCount=0; #emptySince=null; #emptySeconds=0;
    #query={count:0,totalMS:0}; #processing={count:0,totalMS:0};

    constructor({authority,generator=null,worldTime=0,config={},snapshot=null}){
        if(!authority||!['node','cargo','demand','available','route','prepare','commit','abort','transaction','hasReferences']
            .every(k=>typeof authority[k]==='function'))throw new TypeError('market authority port');
        this.#authority=authority; this.#generator=generator; this.#config={...defaults,...config};
        const c=this.#config;
        if(!integer(worldTime)||!['version','reviewSeconds','historySeconds','eventLimit'].every(k=>integer(c[k],1))||
            !integer(c.minDisplaySeconds)||!integer(c.npcWindowSeconds)||!integer(c.seed)||c.seed>0xffffffff||
            typeof c.npc!=='boolean')throw new RangeError('market configuration');
        this.#now=worldTime; this.#rng=c.seed>>>0; this.#emptySince=worldTime;
        if(snapshot)this.#restore(snapshot);
        else this.#schedule(worldTime+c.reviewSeconds,'review');
    }

    get worldTime(){return this.#now}
    #random(){this.#rng=(Math.imul(this.#rng,1664525)+1013904223)>>>0;return this.#rng/4294967296}
    #schedule(at,kind,data){
        if(!integer(at)||at<this.#now)throw new RangeError('event precedes market clock');
        this.#queue.push({at,kind,seq:++this.#seq,data:clone(data)});
    }
    #record(type,offer=null,reason=null,previous=null,details=null){
        const event={eventId:++this.#version,eventType:type,worldTime:this.#now,contractId:offer?.contractId??null,
            demandId:offer?.demandId??details?.demandId??null,previousStatus:previous?.marketStatus??null,
            newStatus:offer?.marketStatus??null,previousVersion:previous?.contractVersion??null,
            newVersion:offer?.contractVersion??null,previousQuoteVersion:previous?.quoteVersion??null,
            quoteVersion:offer?.quoteVersion??null,quotedReward:offer?.quotedReward??null,
            reason,allocationId:offer?.allocationId??null,details:clone(details)};
        this.#metrics[type]=(this.#metrics[type]??0)+1;
        this.#logs.push(event);
        if(this.#logs.length>this.#config.eventLimit)this.#logs.shift();
        if(event.contractId&&this.#offers.has(event.contractId)){
            const h=this.#history.get(event.contractId)??[];
            h.push(event);
            if(h.length>32)h.shift();
            this.#history.set(event.contractId,h);
        }
        if(this.#active.size===0&&this.#emptySince===null)this.#emptySince=this.#now;
        if(this.#active.size>0&&this.#emptySince!==null){
            this.#emptySeconds+=this.#now-this.#emptySince;
            this.#emptySince=null;
        }
    }
    #ledgerAdjustment(map,k,delta){
        const next=(map.get(k)??0)+delta;
        if(next<0||!integer(next))throw new Error('market allocation invariant');
        if(next)map.set(k,next);else map.delete(k);
    }
    #expose(offer,sign){
        for(const {cargoId,quantity} of offer.cargoLines){
            this.#ledgerAdjustment(this.#offered,key(offer.demandId,cargoId),sign*quantity);
            this.#ledgerAdjustment(this.#exposure,key(offer.originNodeId,cargoId),sign*quantity);
        }
    }
    #index(offer){
        addIndex(this.#byDemand,offer.demandId,offer.contractId);
        addIndex(this.#byOrigin,offer.originNodeId,offer.contractId);
        addIndex(this.#byDestination,offer.destinationNodeId,offer.contractId);
        if(visible(offer.marketStatus))this.#active.add(offer.contractId);
        if(allocated(offer.marketStatus))this.#expose(offer,1);
    }
    #remaining(demand,cargo){
        const q=demand?.lines?.find(x=>x.cargoId===cargo);
        if(!q)return 0;
        const counts=[q.reserved??0,q.inTransit??0,q.delivered??0,q.cancelled??0];
        if(!integer(q.total)||!counts.every(n=>integer(n))||counts.reduce((a,b)=>a+b,0)>q.total)
            throw new RangeError('authority demand invariant');
        return q.total-counts.reduce((a,b)=>a+b,0);
    }

    #validate(offer,exclude=null){
        if(!offer||offer.schemaVersion!==1||!['contractId','demandId','originNodeId','destinationNodeId','serviceType','transportMode']
            .every(k=>id(offer[k]))||offer.originNodeId===offer.destinationNodeId||!Array.isArray(offer.cargoLines)||
            !offer.cargoLines.length||!Number.isFinite(offer.difficulty)||offer.difficulty<0)return fail('InvalidSchema');
        const demand=this.#authority.demand(offer.demandId);
        if(!demand)return fail('UnknownDemand');
        if(demand.destinationNodeId!==offer.destinationNodeId)return fail('InvalidDestination');
        if(!this.#authority.node(offer.originNodeId))return fail('InvalidOrigin');
        if(!this.#authority.node(offer.destinationNodeId))return fail('InvalidDestination');
        if(this.#authority.node(offer.originNodeId).open===false||this.#authority.node(offer.destinationNodeId).open===false)
            return fail('FacilityClosed');
        if(!validQuote(offer))return fail('InvalidQuotation');
        if(!integer(offer.expiresAt)||offer.expiresAt<=this.#now||
            (offer.minDisplaySeconds!=null&&(!integer(offer.minDisplaySeconds)||
                offer.minDisplaySeconds>offer.expiresAt-(exclude?.publishedAt??this.#now))))return fail('InvalidSchedule');
        const route=this.#authority.route(offer.originNodeId,offer.destinationNodeId,offer.transportMode);
        if(!route?.available)return fail(route?.reason??'NoFeasibleRoute');
        const seen=new Set();
        let massKg=0,volumeM3=0;
        for(const line of offer.cargoLines){
            const {cargoId,quantity}=line??{};
            const cargo=this.#authority.cargo(cargoId);
            if(!cargo||!integer(quantity,1)||seen.has(cargoId)||!price(cargo.massKg)||!price(cargo.volumeM3))
                return fail('InvalidCargo',cargoId);
            seen.add(cargoId); massKg+=cargo.massKg*quantity; volumeM3+=cargo.volumeM3*quantity;
            const released=exclude?cargoAmount(cargoId,exclude.cargoLines):0;
            const remaining=this.#remaining(demand,cargoId);
            if(quantity>remaining)return fail(demand.cancelled?'DemandCancelled':remaining===0?'DemandSatisfied':'InsufficientDemand',cargoId);
            if(quantity>remaining-(this.#offered.get(key(offer.demandId,cargoId))??0)+released)
                return fail('AllocationConflict',cargoId);
            const available=this.#authority.available(offer.originNodeId,cargoId);
            if(!integer(available)||quantity>available-(this.#exposure.get(key(offer.originNodeId,cargoId))??0)+released)
                return fail('InsufficientSupply',cargoId);
        }
        if(!Number.isFinite(massKg)||!Number.isFinite(volumeM3))return fail('InvalidCargo');
        return {success:true,massKg,volumeM3,demandVersion:demand.version};
    }

    publish(candidate){
        const status={contractId:id(candidate?.contractId)?candidate.contractId:null,demandId:candidate?.demandId??null,marketStatus:'Generated'};
        this.#record('Generated',status);
        const result=this.#used.has(status.contractId)?fail('DuplicateContract'):this.#validate(candidate);
        if(!result.success){
            this.#rejections[result.reason]=(this.#rejections[result.reason]??0)+1;
            this.#record('Rejected',{...status,marketStatus:'Rejected'},result.reason,status,result.details);
            return result;
        }
        const o={...clone(candidate),...result,contractVersion:1,quoteVersion:1,marketStatus:'Available',
            publishedAt:this.#now,createdAt:this.#now,lastUpdatedAt:this.#now,allocationId:'allocation:'+candidate.contractId};
        delete o.success;
        this.#used.add(o.contractId); this.#offers.set(o.contractId,o); this.#index(o);
        this.#schedule(o.expiresAt,'expire',{contractId:o.contractId,version:o.contractVersion});
        if(this.#config.npc&&candidate.npc!==false){
            const display=candidate.urgent===true?0:candidate.minDisplaySeconds??this.#config.minDisplaySeconds;
            const at=this.#now+display+Math.floor(this.#random()*(this.#config.npcWindowSeconds+1));
            if(at<o.expiresAt)this.#schedule(at,'npc',{contractId:o.contractId});
        }
        this.#record('OfferPublished',o,null,status);
        return {success:true,offer:clone(o)};
    }

    revise(contractId,patch={},reason='MarketPriceChanged'){
        const previous=this.#offers.get(contractId);
        if(!previous||!visible(previous.marketStatus))return fail('Unavailable');
        const allowed=['cargoLines','serviceType','difficulty','transportMode','expiresAt','quotedReward','referenceCost','worldStateVersion'];
        const incoming=Object.fromEntries(allowed.filter(k=>Object.hasOwn(patch,k)).map(k=>[k,patch[k]]));
        const next={...previous,...clone(incoming)};
        const valid=this.#validate(next,previous);
        if(!valid.success)return valid;
        const changed=terms.some(k=>JSON.stringify(next[k])!==JSON.stringify(previous[k]));
        const quoted=next.quotedReward!==previous.quotedReward||next.referenceCost!==previous.referenceCost;
        if(!changed&&!quoted&&next.worldStateVersion===previous.worldStateVersion)return {success:true,offer:clone(previous)};
        next.contractVersion+=Number(changed);next.quoteVersion+=Number(quoted);
        Object.assign(next,{lastUpdatedAt:this.#now,massKg:valid.massKg,volumeM3:valid.volumeM3,demandVersion:valid.demandVersion});
        this.#expose(previous,-1);this.#expose(next,1);this.#offers.set(contractId,next);
        if(changed)this.#schedule(next.expiresAt,'expire',{contractId,version:next.contractVersion});
        this.#record('OfferRevised',next,reason,previous,{oldTerms:Object.fromEntries([...terms,'quotedReward','referenceCost'].map(k=>[k,previous[k]]))});
        return {success:true,offer:clone(next)};
    }

    #terminal(o,status,reason){
        const previous={...o};
        if(allocated(o.marketStatus))this.#expose(o,-1);
        this.#active.delete(o.contractId);
        o.marketStatus=status; o.lastUpdatedAt=this.#now; o.reason=reason;
        if(status==='Withdrawn'||status==='Expired'){
            this.#lifetime+=this.#now-o.publishedAt;this.#terminalCount++;
        }
        this.#schedule(this.#now+this.#config.historySeconds,'archive',{contractId:o.contractId});
        this.#record(status==='Expired'?'OfferExpired':status==='Withdrawn'?'OfferWithdrawn':'CarrierAssigned',o,reason,previous);
        if(status==='Expired'||status==='Withdrawn'){
            try {this.#authority.offerReleased?.({contractId:o.contractId,demandId:o.demandId,reason});}
            catch {this.#record('AuthorityNotificationFailed',o,reason);}
        }
    }
    withdraw(contractId,reason='EconomicStateChanged'){
        const o=this.#offers.get(contractId);
        if(!o||!visible(o.marketStatus))return fail('Unavailable');
        this.#terminal(o,'Withdrawn',reason);
        return {success:true};
    }
    #revalidate(ids){
        const offers=[...ids].map(id=>this.#offers.get(id)).filter(o=>visible(o?.marketStatus))
            .sort((a,b)=>b.publishedAt-a.publishedAt||b.contractId.localeCompare(a.contractId));
        for(const o of offers){
            if(o.expiresAt<=this.#now){this.#terminal(o,'Expired','AcceptanceDeadline');continue}
            const valid=this.#validate(o,o);
            if(!valid.success)this.#terminal(o,'Withdrawn',valid.reason);
            else if(o.demandVersion!==valid.demandVersion){
                const previous={...o};
                o.demandVersion=valid.demandVersion;o.lastUpdatedAt=this.#now;
                this.#record('AllocationRevalidated',o,'DemandVersionChanged',previous);
            }
        }
    }

    enqueueWorldEvent(at,event){
        if(!event||!id(event.type))throw new TypeError('world event');
        if(event.type==='PeriodicMarketReview')throw new RangeError('reviews are scheduled by the market');
        this.#schedule(at,'world',event);
    }
    #world(event){
        const impact=this.#authority.applyEvent?.(clone(event),this.#now)??event;
        const affected=new Set(impact.contractIds??[]);
        for(const [index,list] of [[this.#byDemand,impact.demandIds],[this.#byOrigin,impact.nodeIds],[this.#byDestination,impact.nodeIds]])
            for(const item of list??[])for(const offer of index.get(item)??[])affected.add(offer);
        this.#record(event.type,null,null,null,{...impact});
        this.#revalidate(affected);
        if(event.type==='MarketPriceChanged'&&this.#authority.quotation)
            for(const contractId of affected){
                const o=this.#offers.get(contractId);
                if(visible(o?.marketStatus)){
                    const quote=this.#authority.quotation(clone(o),this.#now);
                    if(quote){
                        const output=this.revise(contractId,quote);
                        if(!output.success)this.#record('RevisionRejected',o,output.reason,null,output.details);
                    }
                }
            }
        this.#generate(impact.demandIds??[]);
    }
    #generate(demandIds){
        if(!this.#generator)return;
        for(const demandId of new Set(demandIds)){
            const balance=this.demandAllocation(demandId);
            if(!balance||!balance.lines.some(x=>x.unassigned>0))continue;
            for(const candidate of this.#generator(balance,this.#now)??[])this.publish(candidate);
        }
    }
    nextEventTime(){return this.#queue.peek()?.at??null}
    advanceTo(to){
        if(!integer(to)||to<this.#now)throw new RangeError('market clock only advances');
        while(this.#queue.peek()?.at<=to){
            const e=this.#queue.pop(), start=performance.now();
            this.#now=e.at;
            const o=this.#offers.get(e.data?.contractId);
            switch(e.kind){
            case 'world': this.#world(e.data);break;
            case 'expire':
                if(visible(o?.marketStatus)&&o.contractVersion===e.data.version)
                    this.#terminal(o,'Expired','AcceptanceDeadline');
                else if(o?.marketStatus==='AssignmentPending'&&o.expiresAt<=this.#now)
                    this.abortAssignment(this.#pending.get(o.contractId).assignmentId,'AcceptanceDeadline');
                break;
            case 'review':
                this.#revalidate(this.#active);
                this.#generate(this.#authority.demandIds?.()??[]);
                this.#schedule(this.#now+this.#config.reviewSeconds,'review');
                break;
            case 'npc':
                if(visible(o?.marketStatus)){
                    const carrier=this.#authority.npcCarrier?.(clone(o),this.#now);
                    if(carrier)this.requestAssignment({contractId:o.contractId,carrierId:carrier,carrierType:'NPC',
                        expectedContractVersion:o.contractVersion,expectedQuoteVersion:o.quoteVersion,idempotencyKey:'npc:'+e.seq});
                }
                break;
            case 'archive':
                if(o&&!allocated(o.marketStatus)&&o.marketStatus!=='AssignmentPending'){
                    if(this.#authority.hasReferences(o.contractId))this.#schedule(this.#now+this.#config.historySeconds,'archive',e.data);
                    else {
                        const archived={...o,marketStatus:'Archived',archiveReason:o.reason??'RetentionElapsed',
                            archivedAt:this.#now};
                        this.#record('OfferArchived',archived,archived.archiveReason,o);
                        this.#archives.set(o.contractId,{offer:archived,history:this.#history.get(o.contractId)??[]});
                        if(this.#archives.size>this.#config.eventLimit)this.#archives.delete(this.#archives.keys().next().value);
                        this.#offers.delete(o.contractId);this.#history.delete(o.contractId);
                        removeIndex(this.#byDemand,o.demandId,o.contractId);removeIndex(this.#byOrigin,o.originNodeId,o.contractId);
                        removeIndex(this.#byDestination,o.destinationNodeId,o.contractId);
                        for(const k of this.#requestKeysByOffer.get(o.contractId)??[])this.#requests.delete(k);
                        this.#requestKeysByOffer.delete(o.contractId);
                    }
                }
                break;
            }
            this.#processing.count++;this.#processing.totalMS+=performance.now()-start;
        }
        this.#now=to;
    }

    validateAssignment(request){
        if(!request||!['contractId','carrierId','idempotencyKey'].every(k=>id(request[k]))||
            !['Player','NPC'].includes(request.carrierType)||!integer(request.expectedContractVersion,1)||
            !integer(request.expectedQuoteVersion,1))return fail('InvalidAssignment');
        const o=this.#offers.get(request.contractId);
        if(!o||!visible(o.marketStatus))return fail(o?.marketStatus==='AssignmentPending'||assigned(o?.marketStatus)?
            'AssignmentConflict':'Unavailable');
        if(o.expiresAt<=this.#now)return fail('Expired');
        if(o.contractVersion!==request.expectedContractVersion||o.quoteVersion!==request.expectedQuoteVersion)
            return fail('VersionConflict',{contractVersion:o.contractVersion,quoteVersion:o.quoteVersion});
        if(request.carrierType==='NPC'&&o.urgent!==true&&this.#now<o.publishedAt+(o.minDisplaySeconds??this.#config.minDisplaySeconds))
            return fail('MinimumDisplayTime');
        return this.#validate(o,o);
    }

    prepareAssignment(request){
        const signature=JSON.stringify([request?.contractId,request?.carrierId,request?.carrierType,
            request?.expectedContractVersion,request?.expectedQuoteVersion]);
        const cached=this.#requests.get(request?.idempotencyKey);
        if(cached)return cached.signature===signature?clone(cached.result):fail('IdempotencyConflict');
        const valid=this.validateAssignment(request);
        if(!valid.success){
            this.#record('AssignmentRejected',this.#offers.get(request?.contractId),valid.reason);
            return valid;
        }
        const o=this.#offers.get(request.contractId);
        const assignmentId='assignment:'+o.contractId+':'+(++this.#seq);
        const tx={assignmentId,request:clone(request),contractSnapshot:clone(o),signature};
        const previous={...o};
        this.#active.delete(o.contractId);this.#expose(o,-1);
        o.marketStatus='AssignmentPending';o.lastUpdatedAt=this.#now;
        this.#pending.set(o.contractId,tx);
        this.#record('AssignmentPrepared',o,null,previous);
        let result;
        try {result=this.#authority.prepare(clone(tx),this.#now);}
        catch {return this.abortAssignment(assignmentId,'AuthorityPrepareFailed');}
        if(!result?.success)return this.abortAssignment(assignmentId,result?.reason??'ReservationConflict');
        return this.#remember(tx,{success:true,pending:true,assignmentId,contractSnapshot:clone(tx.contractSnapshot)});
    }
    #remember(tx,result){
        this.#requests.set(tx.request.idempotencyKey,{signature:tx.signature,contractId:tx.request.contractId,result:clone(result)});
        addIndex(this.#requestKeysByOffer,tx.request.contractId,tx.request.idempotencyKey);
        return result;
    }
    #finish(tx){
        const o=this.#offers.get(tx.request.contractId);
        this.#pending.delete(o.contractId);
        o.assignedCarrierId=tx.request.carrierId;o.assignmentId=tx.assignmentId;
        this.#terminal(o,tx.request.carrierType==='NPC'?'AssignedToNPC':'AssignedToPlayer',null);
        return this.#remember(tx,{success:true,assignmentId:tx.assignmentId,contractSnapshot:clone(tx.contractSnapshot)});
    }
    #findTransaction(assignmentId){return [...this.#pending.values()].find(tx=>tx.assignmentId===assignmentId)}
    commitAssignment(assignmentId){
        const tx=this.#findTransaction(assignmentId);
        if(!tx)return fail('UnknownAssignment');
        const o=this.#offers.get(tx.request.contractId);
        if(o.expiresAt<=this.#now)return this.abortAssignment(assignmentId,'AcceptanceDeadline');
        const origin=this.#authority.node(o.originNodeId);
        const destination=this.#authority.node(o.destinationNodeId);
        if(!origin)return this.abortAssignment(assignmentId,'InvalidOrigin');
        if(!destination)return this.abortAssignment(assignmentId,'InvalidDestination');
        if(origin.open===false||destination.open===false)return this.abortAssignment(assignmentId,'FacilityClosed');
        const route=this.#authority.route(o.originNodeId,o.destinationNodeId,o.transportMode);
        if(!route?.available)return this.abortAssignment(assignmentId,route?.reason??'NoFeasibleRoute');
        let result;
        try {result=this.#authority.commit(assignmentId,this.#now);}
        catch {return this.abortAssignment(assignmentId,'AuthorityCommitFailed');}
        return result?.success?this.#finish(tx):this.abortAssignment(assignmentId,result?.reason??'ReservationConflict');
    }
    abortAssignment(assignmentId,reason='AssignmentAborted'){
        const tx=this.#findTransaction(assignmentId);
        if(!tx)return fail('UnknownAssignment');
        const o=this.#offers.get(tx.request.contractId);
        try {
            if(this.#authority.transaction(assignmentId)==='Committed')return this.#finish(tx);
            const result=this.#authority.abort(assignmentId,this.#now);
            if(!result?.success)throw new Error('authority abort failed');
        } catch {
            this.#record('AssignmentRecoveryRequired',o,reason);
            return this.#remember(tx,{...fail('AssignmentRecoveryRequired'),assignmentId,pending:true});
        }
        this.#pending.delete(o.contractId);
        const prior={...o};
        o.marketStatus='Available';o.lastUpdatedAt=this.#now;
        this.#active.add(o.contractId);this.#expose(o,1);
        this.#record('AssignmentAborted',o,reason,prior);
        if(o.expiresAt<=this.#now)this.#terminal(o,'Expired','AcceptanceDeadline');
        else this.#revalidate([o.contractId]);
        return this.#remember(tx,fail(reason));
    }
    requestAssignment(request){
        const result=this.prepareAssignment(request);
        return result.success&&result.pending?this.commitAssignment(result.assignmentId):result;
    }

    demandAllocation(demandId){
        const d=this.#authority.demand(demandId);
        if(!d)return null;
        return {...clone(d),lines:d.lines.map(q=>{
            const offered=this.#offered.get(key(demandId,q.cargoId))??0;
            return {...q,offered,unassigned:this.#remaining(d,q.cargoId)-offered};
        })};
    }
    getOffer(id){return clone(this.#offers.get(id)??this.#archives.get(id)?.offer??null)}
    getOfferHistory(id){return clone(this.#history.get(id)??this.#archives.get(id)?.history??[])}
    getMarketEvents(after=0){return clone(this.#logs.filter(e=>e.eventId>after))}
    getSupplyExposure(originNodeId,cargoId){return this.#exposure.get(key(originNodeId,cargoId))??0}
    getOffersByOrigin(originNodeId,options={}){return this.queryOffers({...options,originNodeId})}
    getOffersByDestination(destinationNodeId,options={}){return this.queryOffers({...options,destinationNodeId})}
    getOffersByDemand(demandId,options={}){return this.queryOffers({...options,demandId})}
    getOffersByCargo(cargoId,options={}){return this.queryOffers({...options,cargoId})}
    queryOffers(options={}){
        const start=performance.now();
        const {originNodeId,destinationNodeId,demandId,status='Available',offset=0,limit=50,sort='publishedAt',
            order='asc'}=options;
        if(!integer(offset)||!integer(limit,1)||limit>10000||!['asc','desc'].includes(order)||
            !['publishedAt','expiresAt','quotedReward','massKg','volumeM3','difficulty'].includes(sort))
            throw new RangeError('market query options');
        const index=demandId?this.#byDemand.get(demandId)??[]:originNodeId?this.#byOrigin.get(originNodeId)??[]:
            destinationNodeId?this.#byDestination.get(destinationNodeId)??[]:null;
        const source=status==='Archived'?[...this.#archives.values()].map(x=>x.offer):
            index!==null?[...index].map(id=>this.#offers.get(id)):
            status==='Available'?[...this.#active].map(id=>this.#offers.get(id)):[...this.#offers.values()];
        const range=(val,min,max)=>(min==null||val>=min)&&(max==null||val<=max);
        const offers=source.filter(o=>{
            if((status!=='All'&&o.marketStatus!==status)||!match(o.originNodeId,originNodeId)||
                !match(o.destinationNodeId,destinationNodeId)||!match(o.demandId,demandId)||
                !['serviceType','transportMode','difficulty'].every(k=>match(o[k],options[k])))return false;
            if(options.region!=null||options.planet!=null){
                const node=this.#authority.node(o.originNodeId);
                if(!match(node?.region,options.region)||!match(node?.planet,options.planet))return false;
            }
            if(options.cargoId!=null||options.cargoCategory!=null||options.cargoTier!=null)
                if(!o.cargoLines.some(line=>{
                    const c=this.#authority.cargo(line.cargoId);
                    return match(line.cargoId,options.cargoId)&&match(c?.category,options.cargoCategory)&&match(c?.tier,options.cargoTier);
                }))return false;
            return range(o.massKg,options.minMassKg,options.maxMassKg)&&range(o.volumeM3,options.minVolumeM3,options.maxVolumeM3)&&
                range(o.quotedReward,options.minReward,options.maxReward)&&
                range(Math.max(0,o.expiresAt-this.#now),options.minRemainingSeconds,options.maxRemainingSeconds);
        });
        offers.sort((a,b)=>(a[sort]-b[sort])*(order==='asc'?1:-1)||(a.contractId<b.contractId?-1:a.contractId>b.contractId?1:0));
        this.#query.count++;this.#query.totalMS+=performance.now()-start;
        return {worldTime:this.#now,marketVersion:this.#version,total:offers.length,items:clone(offers.slice(offset,offset+limit))};
    }
    getMarketStatistics(){
        const assignedOffers=[...this.#offers.values()].filter(o=>assigned(o.marketStatus));
        const published=this.#metrics.OfferPublished??0;
        const demandIds=this.#authority.demandIds?.()??[...this.#byDemand.keys()];
        const demandLines=demandIds.flatMap(id=>this.demandAllocation(id)?.lines??[]);
        const remaining=demandLines.reduce((sum,line)=>sum+line.unassigned+line.offered,0);
        const offered=demandLines.reduce((sum,line)=>sum+line.offered,0);
        return {worldTime:this.#now,marketVersion:this.#version,published,available:this.#active.size,pending:this.#pending.size,
            assignedNPC:assignedOffers.filter(o=>o.marketStatus==='AssignedToNPC').length,
            assignedPlayer:assignedOffers.filter(o=>o.marketStatus==='AssignedToPlayer').length,
            archiveCount:this.#archives.size,counts:{...this.#metrics},
            rejections:{...this.#rejections},eventCount:this.#logs.length,scheduleSize:this.#queue.size,
            supplyExposure:[...this.#exposure.values()].reduce((a,b)=>a+b,0),
            demandAllocationCoverage:remaining>0?offered/remaining:null,
            averageOfferLifetimeSeconds:this.#terminalCount?this.#lifetime/this.#terminalCount:null,
            expiryRate:published?(this.#metrics.OfferExpired??0)/published:0,
            withdrawalRate:published?(this.#metrics.OfferWithdrawn??0)/published:0,
            starvationSeconds:this.#emptySeconds+(this.#emptySince===null?0:this.#now-this.#emptySince),
            queryTiming:{...this.#query},eventTiming:{...this.#processing}};
    }
    getMarketSnapshot(options){return {market:this.queryOffers(options),statistics:this.getMarketStatistics()}}

    save(){
        return clone({schemaVersion:1,configVersion:this.#config.version,config:this.#config,worldTime:this.#now,
            version:this.#version,seq:this.#seq,rng:this.#rng,offers:[...this.#offers.values()],
            used:[...this.#used],requests:[...this.#requests],pending:[...this.#pending],archives:[...this.#archives],
            events:this.#queue.snapshot(),logs:this.#logs,history:[...this.#history],metrics:this.#metrics,
            rejections:this.#rejections,lifetime:this.#lifetime,terminalCount:this.#terminalCount,
            emptySince:this.#emptySince,emptySeconds:this.#emptySeconds});
    }
    #restore(data){
        const d=clone(data);
        if(d?.schemaVersion!==1||d.configVersion!==this.#config.version||
            Object.keys(this.#config).some(k=>d.config?.[k]!==this.#config[k])||
            !['worldTime','version','seq','rng','lifetime','terminalCount','emptySeconds'].every(k=>integer(d[k]))||
            !['offers','used','requests','pending','archives','events','logs','history'].every(k=>Array.isArray(d[k])))
            throw new TypeError('invalid market snapshot');
        this.#now=d.worldTime;this.#version=d.version;this.#seq=d.seq;this.#rng=d.rng;
        this.#used=new Set(d.used);this.#requests=new Map(d.requests);this.#pending=new Map(d.pending);
        for(const [requestKey,row] of this.#requests)addIndex(this.#requestKeysByOffer,row.contractId,requestKey);
        this.#archives=new Map(d.archives);this.#logs=d.logs;this.#history=new Map(d.history);
        this.#metrics=d.metrics;this.#rejections=d.rejections;this.#lifetime=d.lifetime;this.#terminalCount=d.terminalCount;
        this.#emptySince=d.emptySince;this.#emptySeconds=d.emptySeconds;
        for(const o of d.offers){
            if(!this.#used.has(o.contractId)||this.#offers.has(o.contractId)||
                (o.marketStatus==='AssignmentPending'&&!this.#pending.has(o.contractId)))throw new TypeError('corrupt market identity');
            this.#offers.set(o.contractId,o);this.#index(o);
        }
        for(const e of d.events){
            if(!integer(e.at)||e.at<this.#now||!integer(e.seq,1)||e.seq>this.#seq||
                !['world','review','npc','expire','archive'].includes(e.kind))throw new TypeError('corrupt market schedule');
            this.#queue.push(e);
        }
        if([...this.#pending.keys()].some(k=>this.#offers.get(k)?.marketStatus!=='AssignmentPending'))
            throw new TypeError('corrupt pending assignments');
        for(const tx of [...this.#pending.values()])this.abortAssignment(tx.assignmentId,'PendingAssignmentRestore');
    }
}
