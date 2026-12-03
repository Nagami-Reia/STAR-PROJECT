import {G,add,sub,scale,dot,norm,positive,vector} from './units.mjs';

function acceleration(bodies) {
    const result=bodies.map(()=>[0,0,0]);
    for(let i=0;i<bodies.length;i++){
        for(let j=i+1;j<bodies.length;j++){
            const delta=sub(bodies[j].p,bodies[i].p);
            const inverseCube=1/positive(norm(delta),'coincident bodies')**3;
            result[i]=add(result[i],scale(delta,G*bodies[j].massKg*inverseCube));
            result[j]=add(result[j],scale(delta,-G*bodies[i].massKg*inverseCube));
        }
    }
    return result;
}

// Fixed-step, second-order, time-reversible Newtonian kick-drift-kick.
// Callers choose a step small enough to resolve the shortest encounter.
export function integrateGravity(initial,stepS,steps) {
    positive(Math.abs(stepS),'nonzero step');
    if(!Number.isSafeInteger(steps)||steps<0||steps>1e6)throw new RangeError('step count');
    let bodies=initial.map(({p,v,massKg})=>({p:[...vector(p,'position')],v:[...vector(v,'velocity')],massKg:positive(massKg,'mass')}));
    let field=acceleration(bodies);
    for(let k=0;k<steps;k++){
        bodies=bodies.map((b,i)=>{
            const v=add(b.v,scale(field[i],stepS/2));
            return {...b,p:add(b.p,scale(v,stepS)),v};
        });
        field=acceleration(bodies);
        bodies=bodies.map((b,i)=>({...b,v:add(b.v,scale(field[i],stepS/2))}));
    }
    return bodies;
}

export function gravityEnergy(bodies) {
    let energy=0;
    for(let i=0;i<bodies.length;i++){
        energy+=bodies[i].massKg*dot(bodies[i].v,bodies[i].v)/2;
        for(let j=i+1;j<bodies.length;j++)
            energy-=G*bodies[i].massKg*bodies[j].massKg/positive(norm(sub(bodies[i].p,bodies[j].p)),'coincident bodies');
    }
    return energy;
}
