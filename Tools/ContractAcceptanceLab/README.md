# Contract Acceptance Lab

Run from the repository root with Python 3 and a GNU-compatible C++17 compiler such as GCC or Clang on your path.

```sh
python3 Tools/ContractAcceptanceLab/lab.py
```

Open [the local lab](http://127.0.0.1:8770). The runner compiles to a temporary directory, listens on localhost, and starts with a fresh fixture. Set `CXX` to an alternate compiler executable or pass `--port` to change the listening port. The lab works offline.

The board has four synthetic offers for the same commodity at Aster Transfer. Each quote uses the same inventory and demand pool. The C++ process uses the runtime's shared eligibility evaluator and staged commit routine, with fixture adapters for stock, demand, carrier, and save data. The browser sends intent to this process and displays the returned state. The fixture cannot connect to a game session or open Unreal saves.

## Inspect a transaction

1. **Preview current quote** captures the terms and versions in a new request.
2. **Revise quote** changes the current offer. **Accept previewed quote** now reports a version conflict. Refresh the preview to capture the new terms.
3. Choose an injected failure up to **BeforeCommit** and attempt acceptance. Inspect the timeline and check that stock, demand, and the wallet retain their previous values.
4. Choose **AfterCommit** and accept the current preview. The response is lost after the assignment commits. **Repeat last request** recovers the existing receipt.
5. **Save snapshot**, cancel the assignment before pickup, then **Restore saved snapshot** to inspect the assignment and replay record after reloading. The saved fixture is stored by the browser.
6. **Reset fixture**, simulate NPC acceptance, and submit the same offer as a player. The existing assignment wins. Try **Expire offer**, **Set inventory**, and the equipment and license controls to examine eligibility failures.

The fixture uses the existing Aster lifecycle in which accepting reserves stock and demand, and the player pays for pickup later. Vehicle load and wallet stay unchanged across an acceptance.

## Verify

```sh
python3 Tools/ContractAcceptanceLab/lab.py --verify
```

The test runner exercises the shared portable code with pre-commit failures at every stage, post-commit response loss and replay, player and NPC competition, version conflicts, save and restore, cancellation, and immutable accepted terms. Fixed-seed 100, 1,000, and 10,000 request suites replay twice and compare state checksums. Latencies measure in-process fixture calls. The snapshot sizes refer to the fixture's text format.

The optional Chromium smoke test uses Node.js, Playwright, and a running lab.

```sh
node Tools/ContractAcceptanceLab/tests/browser.cjs
```

Set `PLAYWRIGHT_MODULE` to a nonstandard Playwright installation, `CHROMIUM_BIN` to an installed browser, or `ACCEPTANCE_LAB_URL` to an alternate local address. Pass a PNG destination as the first argument to capture the replay result. Native Unreal SaveGame serialization and terminal actions are covered separately.
