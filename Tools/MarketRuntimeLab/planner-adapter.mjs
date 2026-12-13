const identity = value => typeof value === 'string' && value.trim().length > 0
const integer = (value, minimum = 0) => Number.isSafeInteger(value) && value >= minimum
const services = new Set(['Economy', 'Standard', 'Priority', 'Express', 'Critical', 'Scheduled', 'Dedicated'])

function readBatch(batch) {
    if (!integer(batch?.marketEpoch)) throw new TypeError('Invalid planner epoch')
    let rows
    if (batch.schemaVersion === 1 && Array.isArray(batch.offers)) {
        rows = batch.offers.map(row => ({ ...row, planningId: row?.contractId }))
    } else if (batch.schemaVersion === 2 && batch.kind === 'shipmentPlans' && Array.isArray(batch.plans) &&
        batch.diagnostics && typeof batch.diagnostics.reason === 'string') {
        rows = batch.plans
    } else {
        throw new TypeError('Unsupported shipment plan batch')
    }
    if (rows.length > 10000) throw new RangeError('Planner batch exceeds 10000 plans')
    for (const row of rows) {
        if (!row || !['planningId', 'demandId', 'cargoId', 'originNodeId', 'destinationNodeId', 'sourceType', 'shipmentSize']
            .every(field => identity(row[field])) || !services.has(row.serviceType) ||
            !integer(row.quantity, 1) || row.quantity > 1000 ||
            !integer(row.worldStateVersion) || !integer(row.outstandingBefore, row.quantity) ||
            !integer(row.originAvailableBefore, row.quantity)) {
            throw new TypeError('Invalid shipment plan')
        }
    }
    return rows
}

function validQuote(quote, now) {
    return quote && Number.isFinite(quote.quotedReward) && quote.quotedReward > 0 &&
        Number.isFinite(quote.referenceCost) && quote.referenceCost >= 0 &&
        Number.isFinite(quote.difficulty) && quote.difficulty >= 0 &&
        integer(quote.expiresAt, now + 1)
}

export function createPlannerPublisher({ market, resolvePlan, quote, snapshot, contractIdPrefix = 'FMR/' }) {
    if (!market || typeof market.publish !== 'function' || typeof market.demandAllocation !== 'function' ||
        typeof resolvePlan !== 'function' || typeof quote !== 'function' || !identity(contractIdPrefix)) {
        throw new TypeError('Planner publication requires the market, a plan resolver and a quote authority')
    }
    if (snapshot && (snapshot.schemaVersion !== 1 || snapshot.contractIdPrefix !== contractIdPrefix ||
        !integer(snapshot.nextSerial, 1))) throw new TypeError('Invalid planner publisher snapshot')
    let nextSerial = snapshot?.nextSerial ?? 1

    return {
        save: () => ({ schemaVersion: 1, contractIdPrefix, nextSerial }),
        publish(batch) {
            const rows = readBatch(batch)
            const context = { worldTime: market.worldTime, marketEpoch: batch.marketEpoch, schemaVersion: batch.schemaVersion }
            const results = []
            for (const row of rows) {
                const plan = structuredClone(row)
                delete plan.contractId
                const mapped = resolvePlan(structuredClone(plan), { ...context })
                if (!mapped || !['demandId', 'cargoId', 'originNodeId', 'destinationNodeId', 'transportMode']
                    .every(field => identity(mapped[field]))) {
                    results.push({ planningId: plan.planningId, success: false, reason: 'UnresolvedPlan' })
                    continue
                }
                const { demandId, cargoId, originNodeId, destinationNodeId, transportMode } = mapped
                const candidate = {
                    schemaVersion: 1, demandId, originNodeId, destinationNodeId, transportMode,
                    serviceType: plan.serviceType, cargoLines: [{ cargoId, quantity: plan.quantity }],
                    planningId: plan.planningId, worldStateVersion: plan.worldStateVersion,
                    demandSnapshot: market.demandAllocation(demandId), generationReason: plan.sourceType,
                    generationBasis: {
                        planningId: plan.planningId, marketEpoch: context.marketEpoch, plannerSchemaVersion: context.schemaVersion,
                        demandId: plan.demandId, cargoId: plan.cargoId, originNodeId: plan.originNodeId,
                        destinationNodeId: plan.destinationNodeId, shipmentSize: plan.shipmentSize,
                        outstandingBefore: plan.outstandingBefore, originAvailableBefore: plan.originAvailableBefore,
                    },
                }
                const approved = quote(structuredClone(plan), structuredClone(candidate), { ...context })
                if (approved?.success === false || !validQuote(approved, context.worldTime)) {
                    results.push({
                        planningId: plan.planningId, success: false,
                        reason: approved?.success === false && identity(approved.reason) ? approved.reason : 'InvalidQuotation',
                    })
                    continue
                }
                if (nextSerial >= Number.MAX_SAFE_INTEGER) throw new RangeError('Planner publication identity exhausted')
                const contractId = contractIdPrefix + nextSerial
                const { quotedReward, referenceCost, difficulty, expiresAt, urgent, npc, minDisplaySeconds } = approved
                const lockedTerms = { quotedReward, referenceCost, difficulty, expiresAt }
                if (typeof urgent === 'boolean') lockedTerms.urgent = urgent
                if (typeof npc === 'boolean') lockedTerms.npc = npc
                if (minDisplaySeconds != null) lockedTerms.minDisplaySeconds = minDisplaySeconds
                const published = market.publish({ ...candidate, ...lockedTerms, contractId })
                if (published.success) nextSerial++
                results.push({ planningId: plan.planningId, ...published })
            }
            return {
                marketEpoch: batch.marketEpoch,
                diagnostics: structuredClone(batch.diagnostics ?? null),
                published: results.filter(result => result.success).length,
                results,
            }
        },
    }
}
