export function prepareNetwork(document) {
    if (document?.schemaVersion !== 1 || !Array.isArray(document.nodes) || !Array.isArray(document.edges))
        throw new Error('Select a version 1 network.json exported by STAR-PROJECT.');
    const nodes = new Map();
    const outbound = new Map();
    for (const node of document.nodes) {
        if (!node.id || nodes.has(node.id) || !Number.isFinite(node.latitude) || Math.abs(node.latitude) > 90 ||
            !Number.isFinite(node.longitude) || Math.abs(node.longitude) > 180)
            throw new Error('The network has invalid or duplicate facility coordinates.');
        nodes.set(node.id, node);
        outbound.set(node.id, new Map());
    }
    for (const edge of document.edges) {
        const origin = outbound.get(edge.origin);
        if (!origin || !nodes.has(edge.destination) || edge.origin === edge.destination || origin.has(edge.destination) ||
            !Number.isFinite(edge.physicalKm) || edge.physicalKm <= 0 ||
            !Number.isFinite(edge.travelSeconds) || edge.travelSeconds <= 0 ||
            !Number.isFinite(edge.manualKm) || edge.manualKm < 0 ||
            typeof edge.quantumEligible !== 'boolean')
            throw new Error('The network contains an invalid or duplicate route.');
        origin.set(edge.destination, edge);
    }
    if (!document.edges.length) throw new Error('The network contains no available routes.');
    const starts = [...nodes.values()].filter(node => node.type === 'Distribution' && outbound.get(node.id).size);
    const start = starts[0]?.id ?? document.edges[0].origin;
    return { document, nodes, outbound, start };
}

export function orderStops(network, origin, stops) {
    const ordered = [];
    const remaining = new Set(stops);
    remaining.delete(origin);
    while (remaining.size) {
        const next = [...remaining].map(id => network.outbound.get(origin)?.get(id))
            .filter(Boolean).sort((a, b) => a.travelSeconds - b.travelSeconds ||
                a.operatingCostCents - b.operatingCostCents ||
                a.destination.localeCompare(b.destination))[0];
        if (!next) return [];
        ordered.push(next);
        remaining.delete(next.destination);
        origin = next.destination;
    }
    return ordered;
}
