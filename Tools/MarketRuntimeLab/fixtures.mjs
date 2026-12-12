import { ContractMarket } from './market.mjs'

export const fixtureNames = Object.freeze([
    'normal', 'industrial', 'shortage', 'volatile', 'competition',
    'closure', 'prices', 'empty', 'stress',
])

const clone = structuredClone
const pair = (first, second) => JSON.stringify([first, second])
const rejection = reason => ({ success: false, reason })
const success = { success: true }
const maxOffersPerLinePerReview = 100
const manifestLine = (cargoId, total) => ({
    cargoId, total, reserved: 0, inTransit: 0, delivered: 0, cancelled: 0,
})
const outstanding = line =>
    line.total - line.reserved - line.inTransit - line.delivered - line.cancelled

const nodes = [
    { id: 'hub', name: 'Meridian Freight Hub', region: 'Meridian Central', planet: 'Meridian', open: true },
    { id: 'mine', name: 'East Ridge Mine', region: 'Meridian Central', planet: 'Meridian', open: true },
    { id: 'mill', name: 'Basin Steelworks', region: 'Meridian Central', planet: 'Meridian', open: true },
    { id: 'relay', name: 'North Reach Relay', region: 'Meridian North', planet: 'Meridian', open: true },
]
const cargo = [
    { id: 'water', name: 'Bottled Water', category: 'Provisions', tier: 1, massKg: 20, volumeM3: 0.045, rate: 38 },
    { id: 'food', name: 'Ration Crate', category: 'Provisions', tier: 1, massKg: 15, volumeM3: 0.040, rate: 55 },
    { id: 'ore', name: 'Iron Ore', category: 'Industrial', tier: 1, massKg: 100, volumeM3: 0.075, rate: 28 },
    { id: 'steel', name: 'Steel Billets', category: 'Industrial', tier: 2, massKg: 100, volumeM3: 0.050, rate: 42 },
    { id: 'med', name: 'Medical Supplies', category: 'Medical', tier: 3, massKg: 12, volumeM3: 0.060, rate: 95 },
]
const freightRoutes = [
    ['hub', 'mine', 2700, 3200],
    ['hub', 'mill', 3100, 3500],
    ['hub', 'relay', 4200, 1800],
    ['mine', 'mill', 1600, 1000],
    ['mill', 'hub', 2500, 5200],
].map(([origin, destination, durationSeconds, capacityKg]) => [
    pair(origin, destination), { available: true, durationSeconds, capacityKg },
])
const initialInventory = [
    ['hub', 'water', 180], ['hub', 'food', 135], ['hub', 'med', 15],
    ['mine', 'ore', 430], ['mill', 'steel', 340],
]

function provision(id, originNodeId, destinationNodeId, lines, options = {}) {
    return {
        id, originNodeId, destinationNodeId, lines, version: 1,
        lotSize: 8, serviceType: 'Regular', difficulty: 1,
        transportMode: 'Atmospheric', lifetime: 14400, ...options,
    }
}

function scenario(name, size, seed) {
    const regular = [
        provision('supply', 'hub', 'mine', [manifestLine('water', 42), manifestLine('food', 24)]),
        provision('operations', 'hub', 'mill', [manifestLine('water', 32), manifestLine('food', 16)]),
        provision('clinic', 'hub', 'relay', [manifestLine('med', 10)], {
            lotSize: 5, serviceType: 'Critical', difficulty: 3, urgent: true,
        }),
    ]
    const industrial = [
        provision('ore-haul', 'mine', 'mill', [manifestLine('ore', 180)], { lotSize: 10, serviceType: 'Bulk', difficulty: 2 }),
        provision('steel-haul', 'mill', 'hub', [manifestLine('steel', 240)], { lotSize: 16, serviceType: 'Bulk', difficulty: 2 }),
    ]
    const shortageStock = [['hub', 'water', 5], ['hub', 'food', 0], ['hub', 'med', 3]]
    const events = []
    let demands = regular
    let inventory = initialInventory
    let config = {}
    if (name === 'industrial') demands = industrial
    if (name === 'shortage') {
        inventory = shortageStock
        events.push([3600, { type: 'InventoryChanged', nodeId: 'hub', cargoId: 'water', delta: 40 }])
    }
    if (name === 'volatile') {
        events.push(
            [300, { type: 'DemandUpdated', demandId: 'supply', cargoId: 'water', delta: 30 }],
            [900, { type: 'DemandUpdated', demandId: 'supply', cargoId: 'water', delta: -35 }],
            [1800, { type: 'DemandUpdated', demandId: 'operations', cargoId: 'food', delta: 22 }],
        )
    }
    if (name === 'competition') config = { minDisplaySeconds: 30, npcWindowSeconds: 240 }
    if (name === 'closure') {
        events.push(
            [300, { type: 'RouteAvailabilityChanged', originNodeId: 'hub', destinationNodeId: 'mine', available: false }],
            [3600, { type: 'RouteAvailabilityChanged', originNodeId: 'hub', destinationNodeId: 'mine', available: true }],
        )
    }
    if (name === 'prices') {
        events.push(
            [300, { type: 'MarketPriceChanged', multiplier: 1.4 }],
            [900, { type: 'MarketPriceChanged', multiplier: 0.85 }],
            [1500, { type: 'MarketPriceChanged', multiplier: 1.2 }],
        )
    }
    if (name === 'empty') demands = []
    if (name === 'stress') {
        demands = Array.from({ length: size }, (_, index) => {
            const originNodeId = index % 2 ? 'mine' : 'hub'
            const destinationNodeId = index % 2 ? 'mill' : 'mine'
            const cargoId = index % 2 ? 'ore' : 'water'
            const total = 1 + ((Math.imul(index + 1, 2654435761) + seed) >>> 0) % 4
            return provision(`demand-${String(index + 1).padStart(5, '0')}`,
                originNodeId, destinationNodeId, [manifestLine(cargoId, total)], { lotSize: 4 })
        })
        inventory = [['hub', 'water', size * 4], ['mine', 'ore', size * 4]]
        config = { minDisplaySeconds: 300, npcWindowSeconds: 14400 }
    }
    return {
        state: {
            sequence: 0, requestSequence: 0, quoteVersion: 1, multiplier: 1,
            failure: null, nodes: nodes.map(node => [node.id, node]),
            cargo: cargo.map(cargo => [cargo.id, cargo]), routes: freightRoutes,
            demands: demands.map(demand => [demand.id, demand]),
            stocks: inventory.map(([nodeId, cargoId, physical]) => [pair(nodeId, cargoId), { nodeId, cargoId, physical, reserved: 0 }]),
            transactions: [], shipments: [],
        },
        config, events,
    }
}

class FixtureAuthority {
    #state
    #nodes
    #cargo
    #routes
    #demands
    #stocks
    #transactions
    #shipments
    #transfers = new Map()
    #sourceDemandIds = new Map()
    #supplyDemandIds = new Map()
    #schedule

    constructor(state) {
        this.#state = clone(state)
        this.#nodes = new Map(this.#state.nodes)
        this.#cargo = new Map(this.#state.cargo)
        this.#routes = new Map(this.#state.routes)
        this.#demands = new Map(this.#state.demands)
        this.#stocks = new Map(this.#state.stocks)
        this.#transactions = new Map(this.#state.transactions)
        this.#shipments = new Map(this.#state.shipments)
        for (const demand of this.#demands.values()) this.#trackDemand(demand)
        for (const shipment of this.#shipments.values()) {
            if (shipment.status !== 'Delivered') this.#transfers.set(shipment.contractId, shipment)
        }
    }

    bindScheduler(schedule) { this.#schedule = schedule }
    nodeIds() { return [...this.#nodes.keys()] }
    node(id) { return clone(this.#nodes.get(id) ?? null) }
    cargoIds() { return [...this.#cargo.keys()] }
    cargo(id) { return clone(this.#cargo.get(id) ?? null) }
    demandIds() { return [...this.#demands.keys()] }
    demand(id) { return clone(this.#demands.get(id) ?? null) }
    shipments() { return clone([...this.#shipments.values()]) }
    inventoryRows() { return [...this.#stocks.values()].map(row => this.inventory(row.nodeId, row.cargoId)) }
    available(nodeId, cargoId) { return this.inventory(nodeId, cargoId).available }
    inventory(nodeId, cargoId) {
        const row = this.#stocks.get(pair(nodeId, cargoId)) ?? { nodeId, cargoId, physical: 0, reserved: 0 }
        return { ...row, available: row.physical - row.reserved }
    }

    route(originNodeId, destinationNodeId, transportMode) {
        if (transportMode !== 'Atmospheric') return { available: false, reason: 'TransportModeUnavailable' }
        const row = this.#routes.get(pair(originNodeId, destinationNodeId))
        if (!row) return { available: false, reason: 'NoFeasibleRoute' }
        return row.available ? { ...row } : { ...row, reason: 'RouteUnavailable' }
    }

    #trackDemand(demand) {
        for (const nodeId of [demand.originNodeId, demand.destinationNodeId]) {
            const ids = this.#sourceDemandIds.get(nodeId) ?? new Set()
            ids.add(demand.id)
            this.#sourceDemandIds.set(nodeId, ids)
        }
        for (const { cargoId } of demand.lines) {
            const key = pair(demand.originNodeId, cargoId)
            const ids = this.#supplyDemandIds.get(key) ?? new Set()
            ids.add(demand.id)
            this.#supplyDemandIds.set(key, ids)
        }
    }

    #stock(nodeId, cargoId) {
        const key = pair(nodeId, cargoId)
        if (!this.#stocks.has(key)) this.#stocks.set(key, { nodeId, cargoId, physical: 0, reserved: 0 })
        return this.#stocks.get(key)
    }

    #fails(stage) {
        if (this.#state.failure !== stage) return false
        this.#state.failure = null
        return true
    }

    transaction(id) { return this.#transactions.get(id)?.status ?? 'Absent' }
    hasReferences(contractId) { return this.#transfers.has(contractId) }

    prepare(tx) {
        if (this.#fails('prepare')) return rejection('FixturePrepareFailure')
        const { assignmentId, contractSnapshot: { originNodeId, demandId, cargoLines } } = tx
        const demand = this.#demands.get(demandId)
        if (this.#transactions.has(assignmentId)) return rejection('ReservationConflict')
        if (!demand || demand.cancelled) return rejection('DemandCancelled')
        for (const { cargoId, quantity } of cargoLines) {
            const line = demand.lines.find(line => line.cargoId === cargoId)
            if (!line || outstanding(line) < quantity) return rejection('InsufficientDemand')
            if (this.available(originNodeId, cargoId) < quantity) return rejection('InsufficientSupply')
        }
        for (const { cargoId, quantity } of cargoLines) {
            const line = demand.lines.find(line => line.cargoId === cargoId)
            line.reserved += quantity
            this.#stock(originNodeId, cargoId).reserved += quantity
        }
        demand.version++
        this.#transactions.set(assignmentId, { status: 'Prepared', tx: clone(tx) })
        return success
    }

    #cancelRemaining(demand, line) {
        if (demand.cancelled) line.cancelled += outstanding(line)
    }

    abort(assignmentId) {
        const entry = this.#transactions.get(assignmentId)
        if (!entry || entry.status === 'Aborted') return success
        if (entry.status !== 'Prepared') return rejection('ReservationConflict')
        const { demandId, originNodeId, cargoLines } = entry.tx.contractSnapshot
        const demand = this.#demands.get(demandId)
        for (const { cargoId, quantity } of cargoLines) {
            const line = demand.lines.find(line => line.cargoId === cargoId)
            line.reserved -= quantity
            this.#stock(originNodeId, cargoId).reserved -= quantity
            this.#cancelRemaining(demand, line)
        }
        demand.version++
        entry.status = 'Aborted'
        return success
    }

    commit(assignmentId, now) {
        const entry = this.#transactions.get(assignmentId)
        if (entry?.status === 'Committed') return success
        if (this.#fails('commit')) return rejection('FixtureCommitFailure')
        if (entry?.status !== 'Prepared') return rejection('ReservationConflict')
        const { request, contractSnapshot: offer } = entry.tx
        const { originNodeId, destinationNodeId, demandId, contractId, cargoLines, transportMode } = offer
        const demand = this.#demands.get(demandId)
        if (demand.cancelled) return rejection('DemandCancelled')
        const route = this.route(originNodeId, destinationNodeId, transportMode)
        const isNPC = request.carrierType === 'NPC'
        const shipment = {
            shipmentId: assignmentId, contractId, demandId, originNodeId, destinationNodeId,
            cargoLines: clone(cargoLines), carrierId: request.carrierId, carrierType: request.carrierType,
            status: isNPC ? 'InTransit' : 'Reserved',
            arrivalAt: isNPC ? now + route.durationSeconds : null,
        }
        if (isNPC) {
            this.#schedule(shipment.arrivalAt, { type: 'ShipmentDelivered', shipmentId: assignmentId })
            this.#dispatch(shipment)
        }
        entry.status = 'Committed'
        this.#shipments.set(assignmentId, shipment)
        this.#transfers.set(contractId, shipment)
        return success
    }

    #dispatch(shipment) {
        const demand = this.#demands.get(shipment.demandId)
        for (const { cargoId, quantity } of shipment.cargoLines) {
            const line = demand.lines.find(line => line.cargoId === cargoId)
            const stock = this.#stock(shipment.originNodeId, cargoId)
            line.reserved -= quantity
            line.inTransit += quantity
            stock.reserved -= quantity
            stock.physical -= quantity
        }
        demand.version++
        shipment.status = 'InTransit'
    }

    npcCarrier(offer) {
        const index = Number(offer.contractId.split('-').at(-1))
        return `npc-${((Number.isFinite(index) ? index : 0) % 6) + 1}`
    }

    quotation(offer) {
        let reward = 25
        let cost = 12
        for (const { cargoId, quantity } of offer.cargoLines) {
            const cargo = this.#cargo.get(cargoId)
            reward += cargo.rate * quantity
            cost += (0.12 * cargo.massKg + 8 * cargo.volumeM3) * quantity
        }
        const serviceMultiplier = offer.serviceType === 'Critical' ? 1.3 : 1
        return {
            quotedReward: Math.round(reward * serviceMultiplier * this.#state.multiplier),
            referenceCost: Math.round(cost),
            worldStateVersion: this.#state.quoteVersion,
        }
    }

    #demandEvent(event) {
        if (event.type === 'DemandCreated' && event.quantity != null) {
            const { demandId, cargoId, quantity, originNodeId = 'hub', destinationNodeId = 'mine' } = event
            if (typeof demandId !== 'string' || !demandId.trim() || this.#demands.has(demandId) ||
                !this.#cargo.has(cargoId) || !this.#nodes.has(originNodeId) ||
                !this.#nodes.has(destinationNodeId) || originNodeId === destinationNodeId ||
                !Number.isSafeInteger(quantity) || quantity <= 0) throw new RangeError('Invalid fixture demand')
            const demand = provision(demandId, originNodeId, destinationNodeId, [manifestLine(cargoId, quantity)])
            this.#demands.set(demandId, demand)
            this.#trackDemand(demand)
        } else if (event.type !== 'DemandCreated') {
            const demand = this.#demands.get(event.demandId)
            if (!demand) throw new RangeError('Unknown fixture demand')
            if (event.type === 'DemandCancelled') {
                demand.cancelled = true
                for (const line of demand.lines) this.#cancelRemaining(demand, line)
            } else {
                const line = demand.lines.find(line => line.cargoId === event.cargoId)
                if (!line || !Number.isSafeInteger(event.delta) || demand.cancelled ||
                    !Number.isSafeInteger(line.total + Math.max(0, event.delta))) throw new RangeError('Invalid fixture demand change')
                if (event.delta >= 0) line.total += event.delta
                else line.cancelled += Math.min(outstanding(line), -event.delta)
            }
            demand.version++
        }
        return { demandIds: event.demandIds ?? [event.demandId] }
    }

    applyEvent(event) {
        return { ...event, ...this.#applyEvent(event), fixture: true }
    }

    #applyEvent(event) {
        const { nodeId, cargoId, originNodeId, destinationNodeId } = event
        switch (event.type) {
        case 'DemandCreated':
        case 'DemandUpdated':
        case 'DemandCancelled':
            return this.#demandEvent(event)
        case 'InventoryChanged': {
            const current = this.inventory(nodeId, cargoId)
            if (!this.#nodes.has(nodeId) || !this.#cargo.has(cargoId) || !Number.isSafeInteger(event.delta) ||
                !Number.isSafeInteger(current.physical + event.delta)) throw new RangeError('Invalid fixture inventory change')
            this.#stock(nodeId, cargoId).physical = Math.max(current.reserved, current.physical + event.delta)
            return { nodeIds: [nodeId], demandIds: [...(this.#sourceDemandIds.get(nodeId) ?? [])] }
        }
        case 'RouteAvailabilityChanged': {
            const route = this.#routes.get(pair(originNodeId, destinationNodeId))
            if (!route || typeof event.available !== 'boolean') throw new RangeError('Unknown fixture route or availability')
            route.available = event.available
            const demandIds = [...(this.#sourceDemandIds.get(originNodeId) ?? [])].filter(id => {
                const demand = this.#demands.get(id)
                return demand.originNodeId === originNodeId && demand.destinationNodeId === destinationNodeId
            })
            return { nodeIds: [originNodeId, destinationNodeId], demandIds }
        }
        case 'FacilityAvailabilityChanged': {
            const node = this.#nodes.get(nodeId)
            if (!node || typeof event.open !== 'boolean') throw new RangeError('Unknown fixture facility or availability')
            node.open = event.open
            return { nodeIds: [nodeId], demandIds: [...(this.#sourceDemandIds.get(nodeId) ?? [])] }
        }
        case 'MarketPriceChanged':
            if (!Number.isFinite(event.multiplier) || event.multiplier < 0.01 || event.multiplier > 100)
                throw new RangeError('Fixture market price multiplier must be between 0.01 and 100')
            this.#state.multiplier = event.multiplier
            this.#state.quoteVersion++
            return { demandIds: this.demandIds(), multiplier: event.multiplier }
        case 'AssignmentFailure':
            if (!['prepare', 'commit'].includes(event.stage)) throw new RangeError('Unknown fixture failure stage')
            this.#state.failure = event.stage
            return { stage: event.stage }
        case 'ShipmentDispatched': {
            const shipment = this.#shipments.get(event.shipmentId)
            if (shipment?.status !== 'Reserved') throw new RangeError('Fixture shipment is not reserved')
            this.#dispatch(shipment)
            return { demandIds: [shipment.demandId] }
        }
        case 'ShipmentDelivered': {
            const shipment = this.#shipments.get(event.shipmentId)
            if (shipment?.status === 'Delivered') return {}
            if (shipment?.status !== 'InTransit') throw new RangeError('Fixture shipment is not in transit')
            const demand = this.#demands.get(shipment.demandId)
            const demandIds = new Set([shipment.demandId])
            for (const { cargoId, quantity } of shipment.cargoLines) {
                const line = demand.lines.find(line => line.cargoId === cargoId)
                line.inTransit -= quantity
                line.delivered += quantity
                this.#stock(shipment.destinationNodeId, cargoId).physical += quantity
                const receivingDemands = this.#supplyDemandIds.get(pair(shipment.destinationNodeId, cargoId)) ?? []
                for (const id of receivingDemands) demandIds.add(id)
            }
            demand.version++
            shipment.status = 'Delivered'
            this.#transfers.delete(shipment.contractId)
            return { destinationNodeId: shipment.destinationNodeId, demandIds: [...demandIds] }
        }
        default:
            throw new RangeError(`Unknown fixture world event: ${event.type}`)
        }
    }

    generate(demand, now, market) {
        const { originNodeId, destinationNodeId, transportMode } = demand
        const route = this.route(originNodeId, destinationNodeId, transportMode)
        if (!route.available || this.#nodes.get(originNodeId)?.open !== true ||
            this.#nodes.get(destinationNodeId)?.open !== true) return []
        const candidates = []
        const demandSnapshot = this.demand(demand.id)
        for (const line of demand.lines) {
            const { cargoId, unassigned } = line
            const cargo = this.#cargo.get(cargoId)
            const availableInventory = this.available(originNodeId, cargoId)
            const supplyExposure = market.getSupplyExposure(originNodeId, cargoId)
            const surplus = availableInventory - supplyExposure
            const lotSize = Math.min(demand.lotSize, Math.floor(route.capacityKg / cargo.massKg))
            if (lotSize < 1) continue
            const availableToOffer = Math.min(unassigned, surplus, lotSize * maxOffersPerLinePerReview)
            for (let quantity = availableToOffer; quantity > 0; quantity -= lotSize) {
                const previouslyOffered = availableToOffer - quantity
                const offer = {
                    schemaVersion: 1, contractId: `offer-${String(++this.#state.sequence).padStart(5, '0')}`,
                    demandId: demand.id, originNodeId, destinationNodeId,
                    cargoLines: [{ cargoId, quantity: Math.min(quantity, lotSize) }],
                    serviceType: demand.serviceType, difficulty: demand.difficulty, transportMode,
                    expiresAt: now + demand.lifetime, urgent: demand.urgent === true,
                    demandSnapshot,
                    generationReason: demand.serviceType === 'Bulk' ? 'IndustrialHaul' : 'UnassignedDemand',
                    generationBasis: {
                        demandVersion: demand.version, cargoId, unassigned: unassigned - previouslyOffered,
                        availableInventory, supplyExposure: supplyExposure + previouslyOffered,
                        routeCapacityKg: route.capacityKg, lotSize,
                    },
                }
                candidates.push({ ...offer, ...this.quotation(offer) })
            }
        }
        return candidates
    }

    nextRequestId() { return `fixture-assignment:${++this.#state.requestSequence}` }

    save() {
        return clone({
            ...this.#state,
            nodes: [...this.#nodes], cargo: [...this.#cargo], routes: [...this.#routes],
            demands: [...this.#demands], stocks: [...this.#stocks],
            transactions: [...this.#transactions], shipments: [...this.#shipments],
        })
    }
}

export function createFixture(name = 'normal', { seed = 1, size = 1000, snapshot, autoGenerate = true, config = {} } = {}) {
    name = snapshot?.name ?? name
    seed = snapshot?.market?.config?.seed ?? seed
    if (!fixtureNames.includes(name)) throw new RangeError('Unknown fixture scenario')
    if (!Number.isSafeInteger(size) || size < 1 || size > 10000) throw new RangeError('Fixture stress size must be 1–10000')
    if (snapshot && (snapshot.schemaVersion !== 1 || !snapshot.authority || !snapshot.market))
        throw new TypeError('Invalid fixture snapshot')
    const initial = snapshot ? null : scenario(name, size, seed)
    const authority = new FixtureAuthority(snapshot?.authority ?? initial.state)
    const useGenerator = snapshot?.autoGenerate ?? autoGenerate
    const market = new ContractMarket({
        authority,
        generator: useGenerator ? (demand, now) => authority.generate(demand, now, market) : null,
        config: snapshot?.market?.config ?? { ...initial.config, ...config, seed },
        snapshot: snapshot?.market,
    })
    authority.bindScheduler((at, event) => market.enqueueWorldEvent(at, { ...event, fixture: true }))

    function inject(event, at = market.worldTime) {
        market.enqueueWorldEvent(at, { ...event, fixture: true })
        if (at === market.worldTime) market.advanceTo(at)
    }

    if (!snapshot) {
        for (const [at, event] of initial.events) inject(event, at)
        if (autoGenerate && authority.demandIds().length)
            inject({ type: 'DemandCreated', demandIds: authority.demandIds() })
    }
    return {
        name, market, authority, inject,
        save: () => ({ schemaVersion: 1, name, autoGenerate: useGenerator, market: market.save(), authority: authority.save() }),
        assignNPC(contractId) {
            const offer = market.getOffer(contractId)
            if (!offer) return rejection('Unavailable')
            return market.requestAssignment({
                contractId, carrierId: authority.npcCarrier(offer), carrierType: 'NPC',
                expectedContractVersion: offer.contractVersion, expectedQuoteVersion: offer.quoteVersion,
                idempotencyKey: authority.nextRequestId(),
            })
        },
    }
}
