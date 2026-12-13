# Contract acceptance persistence and recovery

## Save ownership

`FFreightEconomySave` carries the freight state inside `USurveyJournal`. The same checkpoint contains the committed stock balance, offer and contract history, cargo custody, ledger, and acceptance receipts. The `FContractInstance` holds the agreed `FDeliveryTerms` and execution history. `FFreightAcceptanceRecord` links a successful request to that contract and records the assigned carrier, vehicle, versions, and acceptance time. The existing contract ID links the reservation, cargo package IDs, and any later pickup or settlement ledger entries.

An acceptance runs synchronously on the game thread. Preparation validates the request and stages its contract and reservation before publishing the new freight state. The accepted instance enters `Reserved`, with the cargo held at its origin pickup point. A failed preparation can discard its staged data. A checkpoint therefore contains either the old state or the committed assignment with its receipt. A saved pending transaction would be needed if preparation later acquired externally visible resources or crossed a checkpoint boundary.

## Durable checkpoint boundary

`ASurveyPawn::WriteCheckpoint` copies `Delivery.Get()` to the journal, validates the journal, and writes the next generation into one of two alternating slots. It retains the previous distinct generation if saving fails. `ContinueCheckpoint` selects the newest valid generation and restores it before initializing the freight network and vessel configuration. The native freight terminal attempts a checkpoint after acceptance and cancellation when saving is enabled. Game saves are distinct from exported market JSON and acceptance previews.

Durability begins with a successful checkpoint. If the process stops after the in-memory commit and before that checkpoint, restoring the earlier generation rolls back the assignment and all its effects together. If the state was saved and the result was lost, retrying the same request resolves the stored receipt with the same assignment ID. The receipt remains available after pickup, cancellation, or settlement, so an old retry cannot reactivate a closed job. Selecting an older checkpoint explicitly restores its earlier state, including the set of receipt keys known at that generation.

| Recovery case | Expected state after restore or retry |
| --- | --- |
| Preparation failed before commit | The offer, inventory, and existing jobs keep their previous state. No receipt is published. |
| Assignment committed and checkpoint saved before response loss | Replay returns the original assignment. Cargo, stock, and ledger are applied once. |
| Process stopped before checkpoint completed | The newest valid checkpoint determines which full state is restored. |
| Same key submitted for different terms or a different identity | A key conflict identifies the request mismatch. |
| Accepted contract later cancelled, delivered, or settled | The original receipt remains linked to its historical contract. |

## Migration and validation

Older schema 2 and 3 freight saves start with an empty receipt list when deserialized. `Restore` retains the existing schema 2 to schema 3 upgrade and Phase I import through `FLogisticsSaveData`. Previously accepted jobs keep their original decision history, frozen terms, stock and custody state, and ledger. Old saves cannot correlate those jobs with a historical request key, so migration leaves them without receipts.

Save validation uses the accepted-contract lookup built for freight validation. A valid receipt has nonempty stable identifiers and a unique key, assignment ID, and source offer. Its source contract contains an `Accepted` transition, and its receipt versions and acceptance time agree with the frozen terms and instance. Unversioned starter terms use the same normalized version shown by the market snapshot. Receipt references may point to a closed contract, and the empty freight schema may carry no receipts. These checks complement the current invariants for stage transitions, package custody, stock and ledger reconciliation.
