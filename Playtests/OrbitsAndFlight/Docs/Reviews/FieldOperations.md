# Field operations interface review

## Screens in the Windows game

[Field log](../../Build/Evidence/FlightOperationsProof/02-field-log.png) · [Iron assay selection](../../Build/Evidence/FlightOperationsProof/03-assay-program.png) · [First survey gate](../../Build/Evidence/FlightOperationsProof/05-circuit.png) · [Banked turn](../../Build/Evidence/FlightOperationsProof/06-banked.png)

## Controls and instruments

| Visible element or string | Player purpose |
|---|---|
| Field Log | Identifies the open book. |
| Track | Sets the route to the selected assignment. |
| Close | Returns control to the surveyor. |
| {count}/4 reports filed | Shows how many geological reports the archive still needs. |
| Tab  Field log | Lets a passenger open the book during the ride. |
| Available | Identifies a commission the office can issue. |
| In Progress | Identifies a commission already underway. |
| Filed | Identifies a recorded geological result. |
| Delivered | Confirms delivery of the complete atlas. |
| Meridian - Quarry 04 basalt | Selects the basalt investigation. |
| Ferrum - Iron assays | Selects the iron prospecting investigation. |
| Rime - Ice contact | Selects the ice boundary investigation. |
| Cinder - Lava chronology | Selects the lava stratigraphy investigation. |
| Orbital Archive | Selects the final delivery. |
| File all 4 reports for the station archive. | Explains what is required to deliver the atlas. |
| All 4 reports filed. Deliver to the station archive. | Directs a player with a complete atlas to the station. |
| All 4 reports delivered to the station archive. | Confirms that the station has received the atlas. |
| Take the express to the Geological Exchange. | Gives the first reachable step from the spaceport. |
| Spaceport express platform | Names the platform the walking compass points toward. |
| Meridian flight circuit logged | Confirms the precision flight is recorded after leaving the cockpit. |
| W / S increase or reduce throttle. A / D bank into a turn. X cuts thrust and brakes. | Describes the throttle, banking and brake controls in the controls menu. |
| Hold Alt for slow WASD translation. Space / Ctrl control lift. Shift boosts. C switches cameras. | Describes vertical thrust, precision translation, boost and camera switching. |
| On foot, R casts the sounding probe. Aim at a sample and press F. Keep it in sight until the reading completes. | Describes how to deploy the probe and finish an exposure reading. |
| E  Board ship     Tab  Field log | Names the two actions available next to the parked ship. |
| W/S  Throttle    A/D  Bank    X  Brake    C  View    Tab  Log | Keeps the steering, braking, camera and book keys available while piloting. |
| Space  Lift off    Ctrl  Descend    Alt + WASD  Fine thrust | Gives the takeoff and precision descent inputs near the ground. |
| R  Cast probe    F  Examine    Tab  Field log | Names the field instrument, examination and book controls on foot. |
| B  Fly the Meridian survey circuit | Offers the optional circuit while parked at the departure bays. |
| Fly through the outbound survey gate. | Identifies the first gate as the flight objective. |
| Fly through the crosswind survey gate. | Identifies the second gate as the flight objective. |
| Pad 02: land within 12 m at under 3 m/s down and 4 m/s across. | Gives the landing bay, lateral tolerance and touchdown limits. |
| Go around. Cross Pad 02 at under 4 m/s and touch down at under 3 m/s. | Tells the pilot how to make another approach after missing the limits. |
| Meridian circuit logged. Precision landing on Pad 02. | Confirms the precision landing has been logged. |
| B  Leave circuit | Shows the key for leaving practice. |
| Practice circuit cancelled. | Confirms that the pilot has ended practice. |
| Pad 02 | Names the bay for the final approach. |
| Outbound gate | Names the first gate on the bearing display. |
| Crosswind gate | Names the second gate on the bearing display. |
| Reading interrupted. Aim at the rock and press F to retry. | Explains how to restart an interrupted observation. |
| Sample return | Identifies a detected exposure in the world and beside its measured range. |
| No sample return. Try closer to an exposure. | Tells the surveyor to try throwing closer to a rock exposure. |
| Long-range sounding unlocked: 220 m. | Explains the extended detection range earned by filing a first report. |
| Probe range: {range} m | Shows the current receiver radius after a throw without a return. |
| THR {throttle}%     {speed} m/s     AGL {alt} m     V/S {climb} m/s | Shows the latched throttle, actual speed, gear clearance and climb or sink rate. |
| BRAKE | Confirms that the pilot is braking. |
| PRECISION | Confirms that precision translation is engaged. |
| BOOST | Confirms that boosted thrust is engaged. |
| Enter  Skip to arrival | Lets the passenger move straight to the arriving platform. |
| Z toggles flight assist. With assist off, lower the throttle with S to coast under local gravity. X brakes. | Explains how to fly with the velocity and hover hold released. |
| ASSIST OFF | Shows when idle engines allow gravity and drag to change the flight path. |
| Flight assist on. | Confirms that the pilot has restored hover and velocity hold. |
| Selected assignment row | Shows which assignment the arrow keys or mouse will select. |
| Office or station name above the objective | Identifies where the player picks up or delivers the work. |
| Next action or recorded finding | Shows the next physical task or the geological conclusion already filed. |
| Target name, range and left or right bearing | Gives the pilot a course even when the destination is behind the aircraft. |
| Open survey gate ring | Marks the volume that advances the practice flight. |
| Diamond over a destination | Locates the target on the ground or at a landing site. |
| Small circle with two wings and a short upper stem | Shows the flight path while the hull can point in another direction. |
| Four marks around a rock face | Shows when the instrument can acquire evidence at the sighted position. |
| Filling acquisition bar | Shows how long to hold the sightline on the same surface. |
| Paired brackets on a sample return | Places the active sounding return over its physical site. |
| Elevation, distance and velocity digits | Distinguishes motion of the hull from a control input. |

## Existing survey text shown in the field log

| String | Player purpose |
|---|---|
| Geological Exchange | Names the current Meridian destination. |
| Core Sample Counter | Names the current Meridian destination. |
| Quarry 04 | Names the current Meridian destination. |
| Walk to the outcrop just outside the counter by the two silos. | Shows the current stage of the Meridian commission. |
| Walk to the sample counter to take the drill core. | Shows the current stage of the Meridian commission. |
| Take the core to the Exchange east of Civic Commons. Its door faces south. | Shows the current stage of the Meridian commission. |
| Quarry 04 report filed in the atlas. | Shows the current stage of the Meridian commission. |
| Assay Office | Names the issuing office. |
| Ochre Pit | Names the field destination. |
| Two exposed cuts at Ochre Pit need iron assays before the next prospecting pass is scheduled. Measure both faces and recommend which cut warrants further work. | Explains the work available from the office. |
| Head to Ochre Pit and measure iron at both exposed cuts. | Directs the surveyor to uncollected evidence. |
| Both cuts measured. Return to the Assay Office. | Sends the completed observations back to the office. |
| {cut} recommended for further work: {rich}% vs. {lean}% Fe by mass. | Shows the filed conclusion. |
| Ice Survey Hall | Names the issuing office. |
| Shelf Margin | Names the field destination. |
| Shelf Margin needs a verified baseline where the ice shelf meets bedrock. Record two points at least 8 m apart along the visible contact so the boundary can be mapped. | Explains the work available from the office. |
| Head to Shelf Margin and mark the ice-bedrock contact. | Directs the surveyor to uncollected evidence. |
| Two contact points saved. Return to the Ice Survey Hall. | Sends the completed observations back to the office. |
| Verified an irregular contact where the pale ice shelf meets the dark bedrock bench. | Shows the filed conclusion. |
| First point saved. Mark a second at least 8 m along the contact. | Specifies the minimum spacing for the second observation. |
| Volcanology Office | Names the issuing office. |
| Lava Flats | Names the field destination. |
| Two overlapping flows meet at Lava Flats, and the office needs their emplacement order for the survey record. Inspect the contact step and determine which flow came first. | Explains the work available from the office. |
| Head to Lava Flats and inspect the overlapping lava flows. | Directs the surveyor to uncollected evidence. |
| Flow contact recorded. Return to the Volcanology Office. | Sends the completed observations back to the office. |
| The lighter, smoother lava flow predates the dark ridged lava tongue. | Shows the filed conclusion. |
| Meridian Survey Station | Names the point of delivery for the atlas. |
