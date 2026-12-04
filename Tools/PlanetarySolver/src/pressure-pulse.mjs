import {add,bounded,cross,dot,finite,norm,positive,scale,sub,vector} from './units.mjs';

const lerp=(a,b,u)=>add(a,scale(sub(b,a),u));

export function createPressurePulse({originM,startS=0,reachM,speedMS,peakImpulseNS,medium='air'}) {
    if(!['air','vacuum'].includes(medium))throw new RangeError('pulse medium');
    positive(reachM,'pulse reach');
    positive(speedMS,'pulse speed');
    bounded(peakImpulseNS,0,Number.MAX_VALUE,'game impulse');
    const expiresS=finite(startS+reachM/speedMS,'pulse end time');
    if(expiresS<=finite(startS,'pulse start time'))throw new RangeError('pulse duration cannot advance this clock');
    return Object.freeze({originM:Object.freeze([...vector(originM,'pulse origin')]),startS,expiresS,
        reachM,speedMS,peakImpulseNS,medium});
}

function firstCrossing(a,b,c) {
    if(c<=0)return null;
    const roots=[];
    if(a===0) {
        if(b!==0)roots.push(-c/b);
    } else {
        const discriminant=b*b-4*a*c;
        if(discriminant<0)return null;
        const q=-0.5*(b+(b<0?-1:1)*Math.sqrt(discriminant));
        if(q===0)roots.push(-b/(2*a));
        else roots.push(q/a,c/q);
    }
    const root=roots.filter(u=>u>=0&&u<=1+1e-10).sort((a,b)=>a-b)[0];
    return root===undefined?null:Math.min(1,root);
}

// Coordinates are SI. The front and attenuation are authored gameplay profiles.
export function samplePressurePulse(pulse,{fromS,toS,previousPointM,pointM,
    previousCentreM=previousPointM,centreM=pointM,transmission=1}) {
    finite(fromS,'previous sample time');
    finite(toS,'current sample time');
    if(toS<=fromS)throw new RangeError('nonpositive sample interval');
    bounded(transmission,0,1,'transmission');
    vector(previousPointM,'previous contact point');
    vector(pointM,'contact point');
    vector(previousCentreM,'previous centre of mass');
    vector(centreM,'centre of mass');
    if(pulse.medium==='vacuum')return null;
    const start=Math.max(fromS,pulse.startS),end=Math.min(toS,pulse.expiresS);
    if(end<=start)return null;
    const startFraction=(start-fromS)/(toS-fromS),endFraction=(end-fromS)/(toS-fromS);
    const p0=scale(sub(lerp(previousPointM,pointM,startFraction),pulse.originM),1/pulse.reachM);
    const p1=scale(sub(lerp(previousPointM,pointM,endFraction),pulse.originM),1/pulse.reachM);
    const delta=sub(p1,p0),r0=(start-pulse.startS)*pulse.speedMS/pulse.reachM;
    const dr=(end-start)*pulse.speedMS/pulse.reachM;
    const u=firstCrossing(dot(delta,delta)-dr*dr,2*(dot(p0,delta)-r0*dr),dot(p0,p0)-r0*r0);
    if(u===null)return null;
    const offset=add(p0,scale(delta,u)),distance=norm(offset);
    if(distance===0)return null;
    const fraction=startFraction+(endFraction-startFraction)*u;
    const hitPointM=lerp(previousPointM,pointM,fraction);
    const impulseNS=scale(offset,pulse.peakImpulseNS*transmission*Math.max(0,1-distance)**2/distance);
    const angularImpulseNMS=cross(sub(hitPointM,lerp(previousCentreM,centreM,fraction)),impulseNS);
    return {elapsedS:start+(end-start)*u,pointM:hitPointM,impulseNS,angularImpulseNMS};
}

export function createPressurePulseModule(pulse,{intervalS=1/120,id='pressure-pulse'}={}) {
    return {id,intervalS,requires:['pulseTargets'],owns:['pulseContacts'],update({timeS,stepS,state}) {
        const contacts=state.read('pulseContacts')??[];
        const reached=new Set(contacts.map(contact=>contact.targetId));
        const ids=new Set();
        const additions=[];
        for(const target of state.read('pulseTargets')) {
            if(typeof target.id!=='string'||!target.id||ids.has(target.id))throw new Error('invalid pulse target ID');
            ids.add(target.id);
            if(reached.has(target.id))continue;
            const hit=samplePressurePulse(pulse,{...target,fromS:timeS-stepS,toS:timeS});
            if(hit)additions.push({targetId:target.id,...hit});
        }
        additions.sort((a,b)=>a.elapsedS-b.elapsedS||(a.targetId<b.targetId?-1:1));
        if(additions.length)state.write('pulseContacts',[...contacts,...additions]);
    }};
}
