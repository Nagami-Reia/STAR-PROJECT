# Meridian logistics network

Every valid FreightCatalog facility supplies a logistics node. The catalog
provides region, radial direction, coordinates, surveyed approach geometry
and berths. Live actors may stream out without removing those nodes. Route
estimates use the catalog's surface-geodesic function. A surface flight is
manual or quantum-capable according to the existing minimum range.
Ground transport and orbital transport are currently unavailable in the
freight route provider. Surface road connections suitable for freight are
not registered by this catalog.

The native route provider supports an explicit sequence or a nearest-neighbor
order of up to 24 surface stops. The order uses estimated travel time and
operating cost as a tie-breaker. The terminal shows an advisory sequence for
loaded cargo and local pickups. The existing navigation controls let the pilot
choose the next stop.

Use **Export logistics network** in the freight terminal. The
`Saved/Logistics/network.json` snapshot contains callsign, location,
coordinate convention, catalog seed, schema and freight layout version,
world time, configuration version, available transport modes and estimated
operating costs. When the source orbital atlas file is available its checksum
identifies the version. Exporting builds the matrix on demand. Market queries
only estimate their candidate routes.

Import the exported snapshot into Economy Lab to place each career at an
actual distribution node. Subsequent offers originate at that career's
current node. The simulator follows loaded legs between distinct delivery
stops, apportions each leg only among its remaining packages and prices an
empty return from an available reverse edge. A synthetic benchmark is
available for comparison. The included fixture verifies the import and
route-aware simulation using four test nodes. It is not a game-world export.
