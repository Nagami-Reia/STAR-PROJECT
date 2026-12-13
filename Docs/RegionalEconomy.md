# Regional economy

Phase III configuration version 2 defines the Meridian distribution,
extraction and processing profiles. Distribution nodes have explicit
external imports. Extraction consumes tools and lubricants to produce ore
and samples. Processing consumes ore and lubricants to produce steel, alloy
and fasteners. Facilities can consume ration crates and water. Recipes run
in whole batches constrained by all inputs and available destination storage
for outputs. Current stock, reserved orders, pending NPC shipments and
offers determine the remaining need.

The default tick is five simulated minutes. On an industry tick, the
economy processes arrived NPC cargo, regular consumption, external supply
and eligible recipes. At most one NPC shipment is dispatched every three
ticks by default. Routes follow the same live catalog. Shipment size is
bounded to half the outstanding need, half the origin balance and the
profile's configured maximum. An NPC shipment that encounters unavailable
storage remains in transit.

The stock map holds free units. A player reservation removes units from free
stock and creates a single set of packages held at the origin. Pickup changes
the holder to the vessel. Delivery changes the holder and credits the
destination. Cancelled unused reservations release stock. The industry
keeps space at the source for returns while a contract is open. Stored goods
and active cargo custody can therefore be reconciled without counting
reserved cargo at two locations.

Migration preserves stock already touched by old saves. Untouched entries
receive explicitly counted initial supply. Industry time, flow totals, and
in-flight NPC stock travel with the journal. The market no longer refills
all commodities on refresh. Accepted commercial terms remain fixed.
