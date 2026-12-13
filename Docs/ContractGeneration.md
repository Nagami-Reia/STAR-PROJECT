# Contract Generator

The Contract Generator plans offers from a snapshot. Its inputs describe
the stock, current freight demand, feasible routes and the reference
vehicle. It has no access to the wallet or to the saved custody state.

## Build and run

Use Node.js and a C++17 compiler. The scripts use `c++` by default. Set
`CXX` to a GCC- or Clang-compatible compiler to use a different binary.

```sh
node Tools/FreightMarket/generate-contracts.mjs
node Tools/FreightMarket/generate-contracts.mjs ./snapshot.json
node Tools/FreightMarket/test-contract-generator.mjs
```

The example snapshot uses fictional sites. Twelve units are requested,
two are committed and one is already offered. The origin has eight free
units, including one already listed. The generator lists two shipments
of four and three units. Two units of open demand remain without stock.
The CLI returns provisional quantities, planning IDs and diagnostics in a
version 2 shipment-plan batch. The runtime publishes the financial quote
through the existing quote builder and assigns a separate contract ID in
the [Market Registry](FreightMarketRuntime.md). The CLI compiles the
same planner that the game source calls.

Input and output contracts are versioned in the two JSON Schema files under
`Tools/FreightMarket/`. Identifiers from the adapter must remain stable.
`requiredDelivery=0` means that no absolute delivery time was provided.
A route must fit between the later of snapshot time and earliest pickup and
the required delivery time, when present.

## Quantities and packaging

- Requested quantity is the shortage before subtracting active commitments.
  The Meridian adapter derives it from target stock, physical stock and free
  storage. Delivered units already count in physical stock.
- Reserved quantity covers the undelivered portion of accepted player
  contracts and in-flight NPC loads. Available offers have their own budget.
  Open quantity is requested less reserved and already offered units.
- Free origin stock excludes hard reservations. The generator also subtracts
  open listings against the same origin and cargo before planning more offers.
  Working budgets decrease after each new proposal, with no change to physical
  stock. Expired and cancelled listings cease to count. The existing runtime
  rechecks the live stock and demand before creating a hard reservation.
- Each listing is capped by open demand, unlisted origin stock, the vehicle's
  mass and volume limits and global and cargo quantity caps. It is rounded
  down to a whole configurable cargo package. Sizes XS through XXL describe
  the resulting mass using configurable upper bounds.
- Higher urgency is planned first. Equal-priority needs use stable seeded
  ordering with configured cargo tier weights. Each round visits a demand
  once before considering another package for that demand. Among feasible
  origins for one need, the shortest estimated time wins. Services are
  drawn from the eligible configured choices and weights. The configured
  weights remain unchanged. The resulting frequency depends on available
  cargo, routes and demand.
- Planning IDs are deterministic for the same snapshot and use the
  origin, market epoch and ordinal namespace. A published offer receives
  its own persistent identity from the registry. Previously quoted terms and historic save records
  retain their values. New offers include schema, demand and client IDs,
  route modes, size, handling tags and market categories. No new save file
  is introduced.

## Integration and limits

The current Meridian adapter supplies measured inventory-resupply needs
and existing surface routes. The portable input also represents provider
labels for production, consumer, scheduled, maintenance, emergency,
redistribution and return demand. Those labels do not imply that a live
provider exists for these sources. The runtime uses the market reference fleet for
planning, with the player profile evaluated at acceptance. Quotes use the existing difficulty and payout rules.

This stage covers offer generation and shipment packaging. The market
runtime also reviews dirty boards and preserves its publication serial in
the existing save. The dedicated Studio UI and shared NPC/player offer
acceptance remain separate stages.

## Verification

The portable C++ test checked deterministic replay after reordering input,
duplicate keys, outstanding quantity and physical-stock conservation across
multiple offers, whole-package rounding, mass and volume separately,
unsupported routes, timing, zero-weight services, and fixture boards of
100, 1,000 and 10,000 offers. The existing 103 quote cases and accounting
replay also ran. The Unreal adapter is present in source. Native build
and runtime verification require UE 5.8.4.
