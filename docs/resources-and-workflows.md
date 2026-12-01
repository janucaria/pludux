# Resources and Workflows

Pludux stores reusable resources. A Backtest records a System × Asset run.

| Resource | Owns | Used by |
| --- | --- | --- |
| Asset | Name, OHLCV mapping, timestamped numeric history | Watchlist and System references |
| Call | Name and records containing Asset, Datetime, Tag, and numeric fields | Systems that select the Call |
| Watchlist | Ordered Initial Assets and dated Add and Remove events | System |
| Strategy | Inputs and defaults, series, long/short rules, execution path, plots | Main and alternate setups |
| Profile | Sizing, drawdown adjustment, insufficient-cash policy | System |
| System | Watchlist, Profile, Main setup, ordered alternate setups, performance settings, Calls mappings, external Asset bindings | Portfolio |
| Market | Minimum quantity and quantity step | Portfolio |
| Broker | Fixed/percentage fee rules | Portfolio |
| Portfolio | Capital, constraints, comparators, ordered Systems | Runner/results |

Editing a Strategy changes its rules across all uses. Changing its inputs or
Entry Filter in a System affects only that setup. Deleting a referenced
resource leaves its owner incomplete until the reference is repaired.

## Resource names

Names are unique within each resource type in a workspace. A Strategy and a
System can both be named `Breakout`. Pludux trims leading and trailing
whitespace and matches names case-sensitively. A blank name on creation becomes
`Unnamed`.

If the name is already in use, Pludux asks you to choose a different name and
keeps your draft open. Duplicating a resource picks the next available copy
name, such as `Breakout Copy 2`. Older workspaces with duplicate names still
open. Pludux marks the affected rows so you can rename them.

## Recommended workflow

1. Import Assets from CSV and verify OHLCV mapping.
2. Set the Watchlist's Initial Assets in order and record any dated membership changes.
3. Create a Strategy in **Strategies**, or import Strategy JSON.
4. Create a Profile and select one of its five sizing methods.
5. Create a System and select its Watchlist and Profile. Choose a Main Strategy,
   set its input overrides and Entry Filter, and add Alternate Strategies in
   evaluation order as needed.
6. Define Market quantity rules and Broker fees.
7. Create a Portfolio, add ordered Systems, configure capacity and comparators,
   then run it.
8. Inspect Chart, Trades, and Overview.

## Strategies and their setups

The Strategy defines named series for its long/short entry, exit, risk,
pyramid, and plot expressions. Each Main or alternate setup references a
Strategy and can override its declared numeric inputs. For example, a System
can reference a breakout Strategy twice with different channel lengths.

The setup's Entry Filter evaluates the theoretical fresh initial Requested
Order and decides whether it enters Portfolio ranking. The filter can combine
standard conditions with `STRATEGY_PERFORMANCE.VALUE`. [Node Reference](nodes.md)

A System expands the Initial Assets and any Assets added later into per-Asset
simulations. All its setups use the same Profile and Strategy Performance
calculation settings. Each setup
maintains its own theoretical trades and performance history for each Asset.
[Execution and Position Lifecycle](execution.md)

## External Asset references

Use a reference Asset to add a market filter to a traded Asset's Strategy.
For example, the BBCA Strategy can use IHSG's close in its long-entry rule.

1. Import BBCA and IHSG as Assets with matching candle schedules and timestamp
   conventions. Check the Close mapping for IHSG.
2. Create a Watchlist that contains BBCA and select it in a System.
3. Import the [BBCA–IHSG Strategy](../data/backtest/samples/bbca_ihsg_filter.json)
   and select it as the System's Main Strategy.
4. In **External Asset References**, select IHSG for the `market` reference.
   Save the workspace to keep the binding.
5. Run a Portfolio containing this System. When IHSG closes above 7,000 and
   the entry is eligible, BBCA fills at BBCA's own close.

An unbound reference, a deleted Asset, or an unknown field blocks the backtest
with a configuration error. A gap in a valid reference returns `NaN` for the
matching bar. The Portfolio's timeline and trading candidates come from its
Watchlists. [External Asset fields](nodes.md#external-asset-fields)

## Calls

The workspace can contain several named Calls. Each Call holds records with
an Asset link, a Datetime, an optional user-defined Tag, and numeric fields. Each
Asset, Datetime, and Tag combination can appear once within a Call. Different
tags, such as `Buy` and `Research`, can appear on the same candle. Two Calls
can hold records with the same key.

During CSV import, map **Asset** and **Datetime**, then review the links to
workspace Assets. If the file supplies tags,
map **Tag** as well. A blank Tag cell or an unmapped Tag column gives the
record an empty Tag. Choose which additional columns to keep for each group,
including **Untagged**. Their headers become field names. Values are stored as
double-precision numbers. Empty, invalid, non-finite, or out-of-range cells
become `NaN`. Zero stays zero. A record can match with no selected fields or
with `NaN` values.

In **Systems**, select the Call to use. Map logical `CALL.FIELD` names to
fields of that Call by Tag in each Main or Alternate setup. For example, one
setup can map `Buy` / `Stop Loss` to `SL1` and another can map it to `SL2`.
The Strategy decides how to act on a matching record.

Pludux validates the CSV structure and keys before updating the selected
Call. Duplicate keys after Asset resolution report both CSV row numbers. A
changed reimport replaces all records in the selected Call as one workspace
edit. Each Portfolio with at least one System that selects that Call
restarts once in full because its
Systems share capital. Failed and identical imports leave runs in place.
Two `NaN` values in the same field count as equal for this comparison.
[Worked CSV import example](data-csv.md#backtest-calls-with-two-stop-alternatives)

## Profiles and sizing

Profiles offer five sizing policies:

- **Risk Distance** fits quantity to an equity-risk allowance divided by the
  Strategy's one-R price distance, accounting for estimated entry and 1R exit fees.
- **Fixed Quantity** starts from a configured unit count.
- **Fixed Budget** converts a configured cash budget to quantity.
- **Equity Fraction** uses a configured fraction of sizing equity.
- **Bayesian Kelly** derives a fraction from the requesting setup’s Strategy Performance; see
  [Bayesian Kelly](strategy-performance-bayesian-kelly.md).

Drawdown adjustment can reduce quantity and/or notional sizing equity in steps.
The Market then applies minimum quantity and rounds down to quantity step.
Broker fees are estimated during sizing. If entry cost exceeds cash, the Profile
either **Rejects** the request or **Caps to Available Cash**, then normalizes
again. A zero or invalid normalized quantity is rejected.

## Markets and Brokers

A Market represents venue quantity rules. A Broker has an ordered set of fee
rules. Each rule is fixed or percentage based; is scoped to **Long**, **Short**,
or **Both**; and triggers on **Entry**, **Exit**, **Buy**, **Sell**, or **All**.
All matching rules are added—the first match does not suppress later matches.

## Portfolio

A Portfolio owns initial capital, Market, Broker, maximum open trades, maximum
combined layers, entry comparator expressions, and ordered Systems. Complete
ranking ties resolve by Portfolio System order and then Watchlist Asset order.
The authoritative union-clock, comparator-visibility, accounting, and valuation
rules are in [Portfolio Backtesting](portfolio-backtesting.md).

## Reproducibility

Keep input CSV and exported Strategy JSON alongside experiment notes. Preserve
Watchlist and System ordering because both are deterministic tie-break inputs.
Save the `.pludux` workspace for convenient restoration, but do not treat result
views as persisted experiment output; see [Persistence](persistence.md).
