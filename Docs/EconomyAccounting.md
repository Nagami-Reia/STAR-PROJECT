# Transport accounting

Phase III journals debit one entry, `transport/<leg>/operating`, as a new
leg closes. The debit uses base, observed operating time, relative manual
distance, jump counts and a configurable per-vehicle fixed charge. The
default vehicle charge is zero. Empty return and repositioning use the same
rates. A loaded leg allocates those cents to its contracts by the existing
chargeable-weight rounding rule. Empty legs retain all of their cost as
unallocated. The allocation describes cost attribution and is not a debit.

Settlement transfers reward less delay, liability and the portion of the
contract's cost still unpaid. This last term supports migrated Phase I and
II legs. Their closed trips and active trip at migration keep the original
deferred settlement treatment. The wallet, ledger and agreed contract
terms survive migration. The saved per-contract prepaid amount must reconcile
with the list of directly debited legs. Duplicate or missing ledger entries
make the save invalid.

The game identifies loaded transport, repositioning for an active tracked job,
personal travel, and observed terminal-to-terminal empty returns. Explicit
`-LogisticsMaintenanceTravel` and `-LogisticsTutorialTravel` classify
individual sessions. Set `accounting.exemptExplicitTestOrTutorial` to enable
the tutorial exception. The default charges every new leg.

The operator-credit option allows a player with a short or negative balance
to load one outstanding recovery order. This posts the ordinary pickup debit.
The order does not grant cash. An outstanding credit order blocks another
financed pickup, and its completion or cancellation releases that restriction.
Normal purchases still require a sufficient balance.
