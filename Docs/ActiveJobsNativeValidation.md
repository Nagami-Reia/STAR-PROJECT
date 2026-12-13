# Active Jobs native validation

## Environment and test status

The project associates with Unreal Engine 5.8 in `StarProject.uproject` and
specifies **Unreal Engine 5.8.4** in the project README. This audit ran on Debian
13, Linux x86-64, using GCC 14.2. The workspace has no `UnrealEditor`,
`UnrealBuildTool`, Unreal 5.8.4 installation, or Windows compiler toolchain.
Its `Content/Survey/SurveySystem.umap` is a Git LFS pointer to a 225 MB asset.
The editor build, native automated tests, packaged gameplay, and Unreal SaveGame
round trips are pending on a compatible host with hydrated Git LFS assets.

| Verification | Status |
| --- | --- |
| Step 04 acceptance fixture and portable eligibility | Passed on Linux, all eight checkpoints |
| Step 04 synthetic stress replay | Passed at 100, 1,000, and 10,000 attempts with zero orphan reservations and invariant violations |
| Step 04 full-state-copy scaling benchmark | Run on Linux using the shared transaction function and a representative portable state |
| `StarProject.Logistics.ActiveJobsAcceptanceAudit` | Native specification written, execution requires Unreal |
| `StarProject.Logistics.AcceptanceTransactions` and `AcceptanceEconomy` | Native regression tests available, execution requires Unreal |
| `StarProject.Missions.DeliveryRoundTrip` | Native Aster terminal, flight, handover, and checkpoint restoration pending |

The additive native test covers the actual acceptance transaction, one job per
assignment, a read-only projection of the two Aster cargo packages, manual plan
persistence and stale plan revision rejection, partial pickup and delivery,
duplicate handover rejection, partial return after cancellation, in-memory
SaveGame serialization, and existing ledger settlement. It uses `RF-01`, `R01-D1-S001`, and `SP-0001`.

## Repeat on the Windows game host

Verify the installed version, hydrate the game's assets, and build from the
repository root. Set `$engine` to the actual 5.8.4 installation.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.8'
Get-Content (Join-Path $engine 'Engine\Build\Build.version')
git lfs pull
.\BuildEditor.ps1 -EngineRoot $engine
.\PackageWindows.ps1 -EngineRoot $engine
```

Confirm in `Engine\Build\Build.version` that the engine is `5.8.4`. Use Visual Studio 2022 C++ Build Tools, a Windows SDK, and
.NET Framework 4.8 SDK as documented in the project README.

Run the logistics group and the live Aster mission in separate launches. Give
the latter a unique profile so it cannot overwrite another active delivery.

```powershell
$game = '.\Build\Native\Windows\StarProject.exe'
& $game '-ExecCmds=Automation RunTests StarProject.Logistics.' '-TestExit=Automation Test Queue Empty' -unattended -log
$profile = "ActiveJobs_$([Guid]::NewGuid().ToString('N').Substring(0,8))"
& $game /Game/Survey/SurveySystem "-SurveyTestProfile=$profile" '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
& $game /Game/Survey/SurveySystem "-SurveyTestProfile=$profile" -VerifyDeliveryRestart '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
```

Inspect the automation results in the launch logs for the three exact
`StarProject.Logistics.` acceptance test names. For the live mission check
both launches: accepted and tracked at Aster, packages loaded and delivered
through the in-game terminal, the older checkpoint restored in-transit cargo,
and the latest checkpoint restored the settlement without a second payout.
For manual validation, open the active job board after acceptance, partial
pickup, save/reload, and delivery. Review the matching job and next action,
then test a plan change and verify that it has no effect on physical custody.
The live mission uses `/Game/Survey/SurveySystem`, which is also the default
editor map for this project.

## Step 04 full-state-copy cost

`FreightAcceptance::CommitAcceptance` copies the entire candidate save before its
first callback. Native publication move-assigns the candidate over the current
save. In addition to copying costs, native `FFreightEconomySave::Valid` scans
contract histories, cargo custody, acceptance records, inventory, transport
history, and ledger entries before the candidate can publish.

This benchmark uses the actual shared C++ transaction coordinator with a **synthetic
portable state**. Each retained contract is represented by contractual terms,
four cargo packages with two custody transfers per package, and an acceptance
receipt. The fixture has four inventory keys and two ledger rows per retained
contract. The final contract is the candidate. A tracked STL allocator counts
requested storage for its strings and containers. Copy timing ends at the
first preparation callback. Publication timing includes moving the candidate
and freeing the original. The total includes those stages and the fixture's
preparation checks. Each row has one warmup and 31 measured samples.

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror -pedantic \
    -I Source/StarProject/Logistics \
    Tools/ActiveJobsLab/tests/acceptance_state_benchmark.cpp \
    -o /tmp/star-acceptance-state-benchmark
/tmp/star-acceptance-state-benchmark
python3 Tools/ContractAcceptanceLab/lab.py --verify
```

| Contracts | Inventory / ledger | Acceptance p50 / p95 | Copy p50 | Publish p50 | Allocations / bytes requested | Peak allocator footprint per transaction |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 100 | 400 / 200 | 0.114 / 0.284 ms | 0.078 ms | 0.033 ms | 4,692 / 0.299 MiB | 0.571 MiB |
| 1,000 | 4,000 / 2,000 | 1.709 / 2.191 ms | 0.910 ms | 0.769 ms | 46,992 / 3.007 MiB | 5.769 MiB |
| 10,000 | 40,000 / 20,000 | 24.042 / 29.493 ms | 10.972 ms | 12.508 ms | 469,992 / 30.228 MiB | 58.013 MiB |

Peak includes the original state and its staged copy during one acceptance,
excluding the benchmark's retained fixture template. Allocator metadata,
process memory, Unreal container behavior, trip history and Unreal's full
save validation are outside this measurement. These figures describe only
copy and destruction in the portable fixture.

The separate Step 04 fixture smoke measured an acceptance mean of 0.093 µs
and P95 of 0.151 µs at 10,000 **attempts**. That small fixture continually
reuses short state. The retained-state test instead increases the number of
contracts and ledger rows held during each single acceptance.

Preserve atomic publication. In a Windows development build, instrument copy,
`FFreightEconomySave::Valid`, and publication separately and use Unreal Insights
Memory timing to check native allocations. If a representative mature save
confirms a gameplay hitch, prototype staging only the affected contract, stock
rows, receipt, and bounded journal records. Exercise all rollback checkpoints
and save recovery again before changing the transaction boundary.
