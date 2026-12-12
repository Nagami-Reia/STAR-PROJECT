# Aster Regional Supply

SP-0001 is the first STAR-PROJECT delivery. The existing Meridian freight catalog supplies both endpoints.
Phase II registers it as the introductory offer in the shared market.
See [Logistics Architecture](LogisticsArchitecture.md) for shared trips, multiple contracts,
market generation and checkpoint migration.

| Dispatch | Delivery | Payload |
| --- | --- | --- |
| RF-01 · Aster Freight Exchange | R01-D1-S001 · Aster Claim 01 | 2 Industrial Tools crates (MEC02), 60 kg, 1,000 CR declared value |

## Play the delivery

1. Use **N** to select Aster Freight Exchange. Fly there, land the vessel, and walk to the dispatch terminal by the main berth.
2. Press **F** at the terminal. Review the quote and choose **Accept Aster Regional Supply**.
3. Choose **Collect Industrial Tools**. The vessel must be landed within the configured terminal service radius. Collection assigns the shipment to its logical hold, posts the pickup charges, and plots Aster Claim 01.
4. Fly the plotted route. The existing quantum drive requires suitable altitude and alignment. The last approach and landing use manual flight. The shipped route is approximately 447 km along the surface. The actual catalog layout determines the distance used for the quote.
5. Walk to the assay terminal at Aster Claim 01. Press **F** and choose **Deliver and settle**. Review the reward, flight cost, delay deductions, net profit, and updated balance.
6. Use **Save checkpoint** at the terminal or **F5** after closing the panel. **F9** or a game restart restores the checkpoint, including cargo and balance. The terminal also offers **Export delivery telemetry** after settlement.

The original freight browser remains available from the terminal and navigation book. The two interaction points use the live station codes with `/PICKUP/01` and `/DELIVERY/01` suffixes. The dispatch, collection, and delivery actions require the existing terminal proximity check. Facility streaming only affects the physical terminal and never owns the shipment.

## Economics and saves

[Config/LogisticsEconomy.json](../Config/LogisticsEconomy.json) holds the shared rates, 50-item catalog, balance, starter contract and provisional hold dimensions. Cargo volumes, handling characteristics, and pricing are initial estimates. This introductory contract uses ordinary cargo in the shared logical vessel hold. The capacity, service radius, terms, and initial balance come from the configuration. The starter offer has no acceptance expiry.

- A reference flight estimates manual distance and time plus one local quantum leg where the existing range supports it. The quote adds a time-based margin adjusted by difficulty, cargo tier and service. Volume affects the mass-based fee when it raises chargeable weight. Declared value is used to calculate the insurance premium.
- The accepted reward, deadline, and billing rates are stored in the contract. Reference and actual travel costs are rounded to cents at the charge boundary. Declared value is not a payout basis. Its effect on the quote comes through the insurance charge.
- Pickup charges handling, load fees, and the insurance premium. Settlement posts the quoted reward less elapsed-time deductions and the actual trip charge. The trip charge uses observed flight time, non-quantum distance, and observed entries into quantum travel. The deadline runs on active simulation time. Opening the navigation or terminal panel stops vessel movement but advances the deadline. The deadline pauses with the game and resumes from its stored value.
- A late delivery can still transfer the cargo. A full forfeiture posts the trip cost without awarding a successful delivery or reputation. Trip liabilities can reduce the balance below zero.
- Each package custody chain and both starter ledger entries are validated on load. Repeated handover actions are rejected by the delivery state. Older journals initialize an empty logistics state. Both save generations include shipment, flight observations, and balance. Accepted checkpoints hold stable site IDs so facility streaming or position changes do not break a shipment. If a custom catalog removes either endpoint, the handover is unavailable until that endpoint is restored.
- Flight, orbital motion, rail, terrain, and cargo mass physics remain separate. The pawn reads vessel and terminal observations for logistics. Plotting the destination calls the existing navigation API.

The introductory shipment establishes a reference for other local deliveries in the market.

## Calibrate the quote

Run the [Economy Lab](../Tools/EconomyLab/README.md) with the same configuration. Import flight records from `Saved/Logistics/` after comparable deliveries to compare the original settlement and the effect of proposed rates. The repository route at approximately 447 km gives an initial model estimate of **337.93 CR** reward, **120.20 CR** cost, and **217.73 CR** net. These are configuration outputs. Use native playtest records before adopting pricing targets. Increase the configuration version when tuning the rates for a new build.

## Verify the build

Build and stage a Windows Development package with the repository’s UE 5.8.4 toolchain. Use a fresh profile for the route. The first test drives the normal freight GUI and flies the route with the repository’s existing input-driven harness. It checks settlement and both checkpoint generations. Restart the executable with the same profile to verify the persisted settlement.

```powershell
$game = '.\Build\Native\Windows\StarProject.exe'
& $game '-SurveyTestProfile=AsterDelivery' '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
& $game '-SurveyTestProfile=AsterDelivery' '-VerifyDeliveryRestart' '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
& $game '-ExecCmds=Automation RunTests StarProject.Logistics' '-TestExit=Automation Test Queue Empty' -log
```

Add `-FreightFilm` and `-FreightEvidence=<directory>` to the first run for visual evidence. The offline C++/JavaScript model test and the native gameplay tests have separate responsibilities. Run `node Tools/EconomyLab/test-model.mjs` to check the pricing calculations without Unreal.

Design sources: [MIT SpaceNet](https://strategic.mit.edu/spacelogistics/space_net.php), [Armar, Cargo Revenue Management for Space Logistics (MIT, 2009)](https://dspace.mit.edu/entities/publication/8d300a25-dfa9-4cb4-bb59-a06de980605f), [Dormans, Simulating Mechanics to Study Emergence in Games](https://cdn.aaai.org/ojs/12477/12477-52-16005-1-2-20201228.pdf), [OpenTTD cargo income](https://wiki.openttd.org/en/Manual/Game%20Mechanics/Cargo%20income).
