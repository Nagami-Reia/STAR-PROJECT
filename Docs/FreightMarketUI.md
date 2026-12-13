# Freight Market UI

Run `python3 -m http.server 8000` from the repository root and open
`http://localhost:8000/Tools/FreightMarketUI/`. The terminal works with a local
HTTP server, including offline. It has no package installation step. Its footer
links to the bilingual design system, which uses the same CSS tokens and symbols.

## Sources and authority

| Mode | Source | Assignment |
| --- | --- | --- |
| Fixture | Twelve deterministic boards and an explicit fixture event feed | Simulated only and reset on reload |
| Snapshot | A version 1 JSON file from the game's **Export market snapshot** action | Read-only preview; accept inside the game |

The native terminal exports `Saved/Logistics/market.json`. Exporting reads the
registry and the current vessel's compatibility. It does not open markets, publish
offers, advance time, or move cargo. The snapshot contains the currently listed
offers across visited facilities. Local and Regional group them by origin and
Network shows the entire file. After a later import, the terminal retains selected
offers that vanished and uses the journal event or the available timing information
to explain their status. The native journal provides publication, expiration,
withdrawal, and player assignment. Quote revision, NPC acceptance, and connection
interruption are supported by the fixture event adapter. Live streaming and remote
assignment require a future authenticated game bridge.

`src/market.mjs` defines the query and view model. Import needs `schemaVersion: 1`
and an `offers` array with unique stable string IDs. Optional root fields include
`revision`, `worldTime`, `currentFacility`, `facilities`, `vehicle`, `player`,
`vesselPosition`, `plannedRoute`, `eventSequence`, and `events`. Facility
coordinates are longitude and latitude in degrees. Monetary fields are integer
cents, distances are kilometres, volume is cubic metres, and world time is
seconds. Offers carry `contractVersion` and `quoteVersion`; compatibility values
and reasons come from the adapter. Missing information displays as unavailable or
unknown. The generated fixture example under `fixtures/` is synthetic.

## Interface and visual language

The game's Navigation Book and the System Atlas set the reference for terminology,
facility codes, and geography. Horizontal scan order follows a freight terminal:
narrow filters, a dense sortable offer book above a map, and a persistent inspector.
Amber identifies the selected offer and loaded route; blue-grey denotes controls and
unloaded routes. Colour states also carry text. IBM Plex Sans and monospaced figures
keep the dense columns aligned. Colour, spacing, focus and typography are in
`styles/tokens.css`. Facility and cargo symbols are original SVG paths in
`src/symbols.mjs` and are available as an SVG sprite in `assets/symbols.svg`.

The map takes coordinates and distance from the adapter. It draws sampled
great-circle arcs and splits paths at the projection seam. Fixture contours and
facility coordinates are synthetic. Snapshot maps show the game's available
facility coordinates on a grid. The browser does not claim to provide a piloting
route, a terrain clearance, or real-time vessel telemetry.

External visual references reviewed for this work include the route selection and
cargo decision sequence in [Euro Truck Simulator 2](https://eurotrucksimulator2.com/)
and [American Truck Simulator](https://americantrucksimulator.com/), the map focus
and target selection in [NASA Eyes](https://eyes.nasa.gov/), and the restrained
controls and typography in the [Vitsœ design principles](https://www.vitsoe.com/us/about/good-design).
The interface and symbols are original to this prototype.

## Slate integration sequence

| Browser component | Unreal handoff |
| --- | --- |
| Query results and selection | Supply rows to a virtualized `SListView`, with stable IDs for selection and comparison. |
| Filter and column configuration | Bind controls to persisted local settings and apply predicates to a read-only model. |
| Inspector and acceptance preview | Read runtime compatibility and quote versions, then submit an explicit versioned request from Slate. |
| Map | Draw geographic routes using the same node coordinates and preserve player map state across refreshes. |
| Event log | Consume bounded registry events and update the selected row by stable ID. |
| EN/ZH | Move labels into Unreal's localization resources and carry the symbol stroke and type scale into Slate styles. |

## Validation and decisions

Run `node --test Tools/FreightMarketUI/tests/model.test.mjs`. With Playwright and
Chromium installed, run `node Tools/FreightMarketUI/tests/browser.cjs` while the
local server is running. Set `MARKET_SCREENSHOTS` to capture the eleven browser
states. The validation run used Chromium 143 at 1600 × 1000 and 1024 × 768 and
measured a mean query time of 1.35 ms for sorting and paging 1,000 fixture offers
over 100 queries. This is a query benchmark, and browser layout was exercised
separately. Native export and component build were not run because Unreal Engine
5.8.4 was unavailable. The screenshot set is in the handoff bundle.

The desktop page shows 12 rows, compact mode shows 16, and the fixture clock
advances through explicit demo controls. Network mode is an overview of the
offers supplied by the adapter. Tiny screens collapse filters and the inspector
into overlays. This design keeps the prototype usable independently of the game.
