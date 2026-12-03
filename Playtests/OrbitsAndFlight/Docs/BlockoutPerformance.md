# Windows frame-time target

The target on the development laptop is 60 frames per second at 1920 × 1080 and 100% render resolution. The 95th-percentile frame time should be at most 16.67 ms in each route. Record the median, 99th percentile and largest hitch alongside that target.

| Test machine | Configuration |
| --- | --- |
| CPU | Intel Core Ultra 7 255HX |
| GPU | NVIDIA GeForce RTX 5060 Laptop GPU, 8151 MiB reported memory |
| Display driver | 621.35 |
| System | Windows 11 build 26300, 15.43 GiB usable RAM |

The six measurements cover descent over a city, walking a public street, turning inside a working office, crossing terrain patches, the transition from a planet to space, and approach to the orbital berth. Each measurement begins from a checkpoint taken during play. The game uses its normal controls, an uncapped frame rate and disabled vertical sync for timing. Keep the window at 1920 × 1080 throughout the recording. Run one game instance and leave compilation and cooking idle during each measurement.

## Blockout Windows measurements

The Development executable was built from `c782db3d3c1d7805fabfa59eb2a931f69fcce57d`. Unreal recorded each game frame in a separate trace while the packaged game ran on D3D12. The traces identify the RTX 5060 Laptop GPU, driver 621.35 and 1920 × 1080 viewport. One game was running during each recording.

| Route | Frames | Median ms | P95 ms | P99 ms | Largest ms | Native movement |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| [Redbank approach](../Build/Evidence/FrameRoute03Approach/frame-times.json) | 1,698 | 6.38 | 9.26 | 10.13 | 388.63 | Descended from 600 m to 142 m above the pad. |
| [Redbank public street](../Build/Evidence/FrameRoute03Street/frame-times.json) | 912 | 6.15 | 8.90 | 9.89 | 17.05 | Walked 29.71 m along the public route. |
| [Assay Office](../Build/Evidence/FrameRoute03Interior/frame-times.json) | 998 | 6.37 | 9.02 | 10.02 | 21.44 | Walked 5.03 m into the working office and looked around. |
| [Remote terrain on Rime](../Build/Evidence/FrameRoute03Streaming/frame-times.json) | 1,486 | 6.24 | 9.10 | 10.26 | 18.53 | Flew 2.11 km across the terrain. |
| [Ferrum to deep space](../Build/Evidence/FrameRoute03Escape/frame-times.json) | 3,373 | 5.97 | 9.17 | 11.66 | 28.82 | Engaged cruise on Ferrum and crossed into the deep-space frame. |
| [Service Berth 01](../Build/Evidence/FrameRoute03Docking/frame-times.json) | 913 | 6.77 | 8.57 | 9.73 | 147.07 | Made the final fine approach and coupled to the berth. |

The 95th percentile met the 16.67 ms target on all six routes. The longest sample, 388.63 ms, was the second frame of the first trace. Its neighbouring game-thread sample reached 400.8 ms while GPU time remained about 6.1 ms. The full raw maximum remains in the table.

## Repeated approach and docking

Each repeat started in a fresh game process, recorded a stationary sample, then recorded the complete movement. On the second Redbank descent the pilot went from 600 m to 137 m. At the station the pilot used fine thrust and coupled to Service Berth 01. Every frame in both movement traces stayed below 16.67 ms. The two long initial samples in the first recordings did not recur.

| Route | Moving frames | P95 ms | P99 ms | Largest moving frame ms | Largest stationary frame ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Redbank approach](../Build/Evidence/FrameWarm03Approach/frame-times.json) | 1,753 | 9.26 | 10.22 | 13.54 | 14.03 |
| [Fine docking and coupling](../Build/Evidence/FrameWarm03Docking/frame-times.json) | 957 | 9.33 | 10.00 | 12.59 | 11.51 |
