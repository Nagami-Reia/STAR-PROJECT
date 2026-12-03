import {G,TAU,finite,positive,bounded,vector,cross,dot,norm,scale,sub} from './units.mjs';

function solveEccentricAnomaly(meanAnomaly, eccentricity) {
    // Residual is monotone. Newton can accelerate, and the live bracket preserves convergence.
    let lo = -Math.PI;
    let hi = Math.PI;
    let value = meanAnomaly;
    for (let i = 0; i < 80; i++) {
        const sine=Math.sin(value);
        const difference=Math.abs(value)<.035 ? value**3*(1/6-value**2*(1/120-value**2/5040)) : value-sine;
        const residual = (1-eccentricity)*value+eccentricity*difference-meanAnomaly;
        if (residual === 0 || hi - lo < 1e-14) break;
        if (residual > 0) hi = value;
        else lo = value;
        const next = value - residual / ((1-eccentricity)+2*eccentricity*Math.sin(value/2)**2);
        value = next > lo && next < hi ? next : (lo + hi) / 2;
    }
    return value;
}

export function propagateElliptic(elements, gravitationalParameter, timeS) {
    const { semiMajorM, eccentricity, inclinationRad, ascendingNodeRad,
        argumentOfPeriapsisRad, meanAnomalyRad, epochS } = elements;
    const a = positive(semiMajorM, 'semi-major axis');
    const e = bounded(eccentricity, 0, 1, 'eccentricity');
    if (e === 1) throw new RangeError('elliptic orbit required');
    const motion = Math.sqrt(positive(gravitationalParameter, 'gravitational parameter') / a ** 3);
    const period = TAU / motion;
    const elapsed = finite(timeS, 'time') - finite(epochS, 'epoch');
    let mean = (finite(meanAnomalyRad, 'mean anomaly') % TAU + motion * (elapsed % period)) % TAU;
    if (mean > Math.PI) mean -= TAU;
    if (mean < -Math.PI) mean += TAU;
    const anomaly = solveEccentricAnomaly(mean, e);
    const root = Math.sqrt((1-e)*(1+e));
    const cosE = Math.cos(anomaly);
    const sinE = Math.sin(anomaly);
    const halfSine2=Math.sin(anomaly/2)**2;
    const rate = motion*a/((1-e)+2*e*halfSine2);
    const i = finite(inclinationRad, 'inclination');
    const node = finite(ascendingNodeRad, 'ascending node');
    const peri = finite(argumentOfPeriapsisRad, 'argument of periapsis');
    const transform = (x, y) => {
        const u = x * Math.cos(peri) - y * Math.sin(peri);
        const w = x * Math.sin(peri) + y * Math.cos(peri);
        return [u * Math.cos(node) - w * Math.cos(i) * Math.sin(node),
                u * Math.sin(node) + w * Math.cos(i) * Math.cos(node),
                w * Math.sin(i)];
    };
    return { p: transform(a * ((1-e)-2*halfSine2), a * root * sinE),
        v: transform(-rate * sinE, rate * root * cosE), period };
}

export function createEphemeris(datasets) {
    const catalogues = new Map();
    for (const [name, bodies] of Object.entries(structuredClone(datasets))) {
        const byId = new Map();
        for (const entry of bodies) {
            if (entry.id == null || byId.has(entry.id)) throw new Error('Invalid or duplicate body ID');
            byId.set(entry.id, entry);
        }
        if([...byId.values()].filter(body=>body.inertialOrigin===true).length>1)
            throw new Error('multiple inertial origins in one dataset');
        for (const body of byId.values()) {
            const visited = new Set([body.id]);
            let parentId = body.parentId;
            while (parentId != null) {
                if (visited.has(parentId) || !byId.has(parentId)) throw new Error('Invalid parent hierarchy');
                visited.add(parentId);
                parentId = byId.get(parentId).parentId;
            }
        }
        catalogues.set(name, byId);
    }
    const add = (a, b) => a.map((value, i) => value + b[i]);
    function state(dataset, id, elapsedSeconds) {
        finite(elapsedSeconds, 'time');
        const catalogue = catalogues.get(dataset);
        const body = catalogue?.get(id);
        if (!body) return null;
        if (body.parentId == null) return body.inertialOrigin === true ? {p:[0,0,0],v:[0,0,0]} : null;
        const parentMass = catalogue.get(body.parentId).massKg;
        const parent = state(dataset, body.parentId, elapsedSeconds);
        if (body.orbit == null || parentMass == null || body.massKg == null || parent == null) return null;
        const relative = propagateElliptic(body.orbit,
            G * (positive(parentMass, 'parent mass') + bounded(body.massKg, 0, Number.MAX_VALUE, 'body mass')),
            elapsedSeconds);
        return {p:add(parent.p, relative.p),v:add(parent.v, relative.v),period:relative.period};
    }
    function trajectory(dataset, id, timeS = 0, samples = 192) {
        if (!Number.isInteger(samples) || samples < 8 || samples > 4096) throw new RangeError('samples');
        const period = state(dataset, id, timeS)?.period;
        if (!period) return null;
        return Array.from({length:samples + 1}, (_, index) =>
            state(dataset, id, timeS + period * index / samples).p);
    }
    return {state, trajectory};
}

// Extract a bound two-body osculating ellipse using oriented angles in the orbit plane.
export function elementsFromState(state, mu, epochS) {
    positive(mu,'gravitational parameter');finite(epochS,'epoch');
    const r=vector(state.p,'position'),v=vector(state.v,'velocity');
    const radius=positive(norm(r),'state radius');
    const h=cross(r,v), hNorm=positive(norm(h),'angular momentum');
    const hAxis=scale(h,1/hNorm);
    const eccentricityVector=sub(scale(cross(v,h),1/mu),scale(r,1/radius));
    const eccentricity=norm(eccentricityVector);
    const inverseA=2/radius-dot(v,v)/mu;
    if (inverseA*radius<1e-7) throw new RangeError('ill-conditioned Cartesian ellipse near escape energy');
    if(inverseA<=0||eccentricity>=1) throw new RangeError('bound, nonradial orbit required');
    const semiMajorM=1/inverseA;
    const node=[-h[1],h[0],0], nodeLength=norm(node);
    const nodeAxis=nodeLength>hNorm*1e-14 ? scale(node,1/nodeLength) : [1,0,0];
    const inclinationRad=Math.atan2(nodeLength,h[2]);
    const ascendingNodeRad=Math.atan2(nodeAxis[1],nodeAxis[0]);
    const periAxis=eccentricity>1e-13 ? scale(eccentricityVector,1/eccentricity) : nodeAxis;
    const oriented=(a,b)=>Math.atan2(dot(hAxis,cross(a,b)),dot(a,b));
    const argumentOfPeriapsisRad=oriented(nodeAxis,periAxis);
    const trueAnomaly=oriented(periAxis,r);
    const eccentricAnomaly=Math.atan2(Math.sqrt(1-eccentricity**2)*Math.sin(trueAnomaly),eccentricity+Math.cos(trueAnomaly));
    return {semiMajorM,eccentricity,inclinationRad,ascendingNodeRad,argumentOfPeriapsisRad,
        meanAnomalyRad:eccentricAnomaly-eccentricity*Math.sin(eccentricAnomaly),epochS};
}
