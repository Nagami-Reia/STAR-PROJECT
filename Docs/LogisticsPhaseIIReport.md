# Logistics Phase II verification

## Reproducible simulation

The baseline uses configuration version 1 and seed 84127. Each strategy
receives 10,000 synthetic offers across 20 independent careers. The attempted
count describes the accepted portion of each offer pool. Income is simulated
profit divided by modeled play time, including waiting and empty returns.
Native gameplay observations are required before these estimates can be used
to calibrate player earnings.

| Strategy | Generated | Attempted | Completed | CR / simulated real hour | Insolvency | Utilization | Empty return |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Beginner | 10000 | 1440 | 98.1% | 599.94 | 0.0% | 10.0% | 51.0% |
| Conservative | 10000 | 1440 | 99.8% | 1111.14 | 0.0% | 13.8% | 43.7% |
| Experienced | 10000 | 1440 | 99.4% | 2730.49 | 0.0% | 19.7% | 35.2% |
| Profit Maximizer | 10000 | 4311 | 96.0% | 4050.95 | 0.0% | 44.6% | 28.6% |
| Batch Delivery | 10000 | 4314 | 97.4% | 3997.70 | 0.0% | 46.0% | 15.6% |
| Exploration-Oriented | 10000 | 1440 | 99.5% | 1353.99 | 0.0% | 13.7% | 38.9% |
| Random Selection | 10000 | 1440 | 99.5% | 1211.97 | 0.0% | 13.7% | 49.8% |

The Aster reference quote stays at 337.93 CR with 120.20 CR reference cost and
217.73 CR reference net. The simulated grouping and offer selection produce
different earnings estimates from this single reference contract. Starting
with zero credits drives all 20 careers in the control run to insolvency.

## Checks executed

- `node Tools/EconomyLab/test-model.mjs` compiled the portable C++ model and
  matched JavaScript across 103 scenarios, covering the original 47 cases and
  adding scheduled windows, market modifiers, insurance and shared-leg rounding.
- `node Tools/EconomyLab/test-simulation.mjs --report` checked 70,000
  generated offers, the initial seed replay, changed-seed sensitivity and the
  zero-balance control.
- `node --check Tools/EconomyLab/app.mjs` checked the browser module syntax.
- `git diff --check` checked the change for whitespace errors.

## Native test entry points

Build the Windows Development package with the repository's UE 5.8.4 toolchain.

```powershell
$game = '.\Build\Native\Windows\StarProject.exe'
& $game '-ExecCmds=Automation RunTests StarProject.Logistics' '-TestExit=Automation Test Queue Empty' -log
& $game '-SurveyTestProfile=AsterDeliveryPhaseII' '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
& $game '-SurveyTestProfile=AsterDeliveryPhaseII' '-VerifyDeliveryRestart' '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
```

The native tests cover contract registration and generation, replay, partial
handover, cancellation, damage rejection, Phase I save migration, saving with
three simultaneous orders, distinct destinations, shared quantum cost, and the
input-driven Aster route and restart. Native compilation, these gameplay tests,
and collection of live calibration data require the engine and packaged game,
which were unavailable for this report.
