# Contract acceptance accounting

The authoritative state is the freight economy in `USurveyJournal`. Contract
publication reads it, while acceptance, cargo custody, industry, and settlement
use the same saved state. All monetary values in the runtime and ledger are
integer cents.

| Inventory or financial quantity | Existing representation and acceptance effect |
| --- | --- |
| Available origin inventory | `FFreightEconomySave::Stock` stores free units. Subtract the shipment quantity once when the assignment commits. |
| Reserved origin inventory | Count active packages with `StockReserved` at the origin pickup point. Acceptance creates these custody records for the units removed from free stock. |
| Physical origin inventory | Sum free stock and reserved packages at the origin. Acceptance leaves the sum unchanged. |
| Published offer exposure | Available offers consume a planning budget. Publishing leaves free stock and physical inventory unchanged. |
| Player demand commitment | `CommittedDemand` counts the undelivered units of active player contracts. The transition from Available to Reserved moves the quantity from offered exposure to committed demand. |
| NPC demand commitment | In-transit units come from `NpcShipments`. Automatic industry dispatch already accounts for offered and committed destination demand. |
| Acceptance debit | Zero under the current economy configuration. |
| Pickup charge | Handling, insurance premium, and mass-based handling cost are debited on the first successful pickup, using `<contract-id>/pickup`. The existing operator-credit rule can fund one active recovery order. |
| Trip expense and payout | Operating expense is charged under the trip accounting rules. The reward and deductions are settled on completion. |

## Reservation and release

Stock, custody, and acceptance state are one local transaction. Validate the
version, stock, and live demand against the current state at submission.
Construction of a candidate assignment may build its pickup package records in
temporary storage. Commit consumes free stock and publishes the assignment
together. A failure before commit leaves both unchanged. Retrying a completed
request must use the recorded result, since the free-stock debit has already
occurred.

Leave origin return headroom in `FreeStorage`: it protects space for goods that
might still be returned, even after they have left the origin. Reporting physical
inventory uses actual custody at the origin. Report delivered units through
destination stock and subtract them from outstanding demand. The commitment does
not satisfy demand before handover.

Before pickup, cancel by returning the reserved origin quantity to free stock
and closing the job. The cancelled offer retains its identity and history. A
subsequent market review can publish a fresh offer if stock and demand support
one. After partial pickup, cancellation releases the still-staged packages and
requires physical return of loaded cargo through the existing return action.
Return releases those loaded units only when they reach origin custody. Ledger
entries follow the existing pickup and return rules.

## NPC dispatch and financial preview

Regional industry can consume or dispatch free stock between market reviews. A
published player offer can consequently become unbacked. Revalidate at
submission and let the market withdraw invalid listings. An independently
dispatched industry shipment has its own identity and commitments. It neither
accepts nor settles a player listing.

Preview should expose the pickup charge and distinguish it from zero due at
acceptance, estimated future operating expense, and expected reward. The
availability of recovery credit can change between preview and pickup. Quote
revision and runtime route updates leave already accepted terms intact.

## Native regression coverage

`StarProject.Logistics.AcceptanceEconomy` exercises the existing Aster starter
through the game action entry point. It checks free and physical stock,
origin and vessel custody, duplicate acceptance, reload before pickup,
cancellation, and the partial-pickup return path. It also checks that accepting
and cancelling an untouched shipment leave the wallet and ledger unchanged.
