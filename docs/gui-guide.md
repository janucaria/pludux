# GUI Guide

Pludux uses a docked layout. On narrow screens, the workspace opens as a
single pane. Use the tabs or the window list at the left end of the tab
bar to switch views. The top toolbar uses icons when space is limited.

On a touch device, tap a text field to open the on-screen keyboard. If
**Show keyboard** appears, tap it to start typing. The workspace resizes
above the keyboard. Swipe within a scrollable list or panel to move through its
content. The web app requires a browser with WebGPU, such as
Chrome on Android or Safari 26 or later on iOS and iPadOS.

## Main windows

The dockspace opens these windows:

- Assets
- Calls
- Watchlists
- Strategies
- Profiles
- Systems
- Markets
- Brokers
- Portfolios
- Chart
- Trades
- Events
- Overview

## Assets window

Use this window to add, edit, import, or delete Assets. It supports CSV import
from file paths and text input. The editor includes:

- Asset Details
- CSV Column Mapping
- Price History

The importer expects exact OHLCV column headers.

## Calls window

Use **Calls** to inspect your named Call resources and their records. Choose
**Import New Call** to create a Call from a CSV. To update a Call, select it
and choose **Replace Records**. Map **Datetime** and **Asset**. Map **Tag**
when the file has tag values you want to use. Choose which numeric columns to
keep for each tag. Empty tags appear blank in the import groups and record
table. Reimport replaces the selected Call's records in one workspace edit.
[Call resources and mappings](resources-and-workflows.md#calls)

## Strategies window

Use this window to create Strategies, edit them, duplicate them, and import or
export JSON. The UI also exposes built-in Strategies and a node editor for
numeric expressions, conditions, and named series. Systems use the same editor
for Entry Filters, and Portfolios use it for Entry Comparators.

Choose the node type first. Its parameters appear below it, and nested nodes
follow the same layout. Search the picker to find options available for that
field. When you switch node types, compatible inputs carry over and other
parameters start with the new node’s defaults. On a phone, tap the picker to
open it, swipe the results to scroll, or tap the search field to type.

For each enabled side, configure the entry **Signal**. Entries, signal exit
rules, and pyramiding each have **Price** and **Asset Lookback**. Choose
**Open**, **Close**, or a custom price expression. Asset Lookback selects how
many real candles back the Signal reads Asset data and indicators. Calls,
position state, and account state use the current decision. Entries also have
**Price Exits Start**. Choose
**Current Bar** to start protective orders after the entry fills or **Next
Bar** to start them at the next real open. [Signal prices and Asset Lookback](execution.md#signal-prices-and-asset-lookback)

Add **Call Matches** to an entry or exit Signal and enter a Tag, such as
`Buy` or `Sell`. It checks for that tag on the execution candle within the
System's selected Call. Leave Tag blank to match an untagged record. Use
**Call Field** with a Tag and logical field name to read a mapped value. In an
open position, **Automatic** uses the attached entry record for that tag and
**Current Candle** uses the execution candle's record. [Call Record values](nodes.md#call-record-values)

## Watchlists window

The Watchlist editor shows **Initial Assets** in membership order, followed by
one row per effective date with separate **Add** and **Remove** lists. Dates
appear in chronological order. New members join in the order shown in **Add**.
Asset order is the final tie-break within a System when Portfolio comparator
keys are equal. [Watchlist membership rules](portfolio-backtesting.md#watchlist-membership)

Choose **Edit Assets** under **Initial Assets** or under a date's **Add** or
**Remove** list. Search for Assets and check or uncheck them to change which
ones appear in that list. **Select Shown** and **Clear Shown** affect the search
results, and other selections stay checked as you search. **Apply** updates the
draft. New entries appear at the end in workspace order, and the row arrows
let you adjust their order. Choose **Save Changes** or **Create Watchlist** to
save the draft.

To start from a file, choose **Import JSON…** in **Watchlists**. Pludux opens the
file as a draft in the same editor used to create and edit Watchlists.

```json
{
  "name": "Monthly rotation",
  "initialAssets": ["BBCA", "BBRI"],
  "events": [
    { "date": "2025-06-02", "add": ["ASII"] },
    { "date": "2025-03-03", "remove": ["BBRI"], "add": ["BMRI"] },
    { "date": "2025-03-03", "add": ["TLKM"] }
  ]
}
```

Provide `name` and `initialAssets`. Omit `events` for a static Watchlist. Each
event needs a date in `YYYY-MM-DD` and at least one Asset in `add` or `remove`.
If a date appears more than once, Pludux combines the two action lists
separately in file order. In the example, March 3 appears first with `BMRI` and
then `TLKM` in **Add**. [Draft Watchlist JSON schema](../data/backtest/schemas/pludux.backtest.watchlist.v1-draft.json)

Review the resolved Assets in the draft. Pludux looks for an exact Asset name
first. If there is no exact match, it uses a name containing the file entry
when exactly one Asset matches. For example, `BBCA` can resolve to `BBCA.csv`.
If a name has several matches or none, select the intended existing Asset or
choose **Discard**. Both actions apply wherever the name appears in the draft.
To discard a name Pludux matched automatically, enable **Show automatic
matches** under **Imported Asset Names**. Discarding a name also removes any
date groups left empty by that action.

Choose **Create Watchlist** once all remaining names are resolved and the membership
history is valid. For example, an Asset must be a member before it can be
removed. **Cancel** discards the draft.

## Profiles window

Use this window to create reusable risk and capital-management policies. A
Profile can be named for a user-defined policy, such as **Conservative**,
**Moderate**, or **Aggressive**; these are not built-in presets. The editor
starts with risk-distance sizing and is where drawdown adjustment and
insufficient-cash settings are configured. Select one Profile for each System.

## Systems window

Select the Watchlist and Profile once for the entire System. In the Main setup,
select a Strategy and configure its Strategy Inputs and Entry Filter. Add
Alternate Strategies in evaluation order, each with its own Strategy, input
overrides, Entry Filter, and activation rule.

The System's Strategy Performance calculation settings apply to all its setups.
Each setup tracks its own theoretical history for each Asset. To edit the
underlying rules shared by its users, open the selected Strategy in **Strategies**.

Use the **Call** selector to choose the Call this System will read. Select
**None** when the System needs no Call. Map each **Call Field** by Tag and
logical field name in its Main or Alternate setup. Configure direction and
any price bounds in the Strategy's entry Signal.
[Worked example](data-csv.md#backtest-calls-with-two-stop-alternatives)

## Markets and Brokers windows

Markets define minimum quantity and quantity step. Brokers define additive
fixed or percentage fee rules by position scope and trigger. These resources
are selected by Portfolios, not embedded in Strategies. See
[Profiles, Markets, and Brokers](risk-market-broker.md).

## Portfolios window

Use this window to configure shared capital, Market (the trading venue or
market context), Broker (the Market's broker or execution provider), capacity
limits, Intrabar Path, entry comparators, and ordered Systems.

The Intrabar Path choices are **Low First**, **High First**, and
**Candle Direction**. All Systems use the selected path for stop and target
orders and for signals that fill at a custom price. [Intrabar Path](execution.md#intrabar-path)

Entry comparators may use Requested Order values, phase-visible market data,
and Strategy Performance from each requesting Strategy setup's immutable
request-discovery snapshot. This applies to initial and pyramiding requests.
Named series and indicators are unavailable. Close fills see the completed
current candle's OHLCV and custom DATA. Open fills and intrabar touches see
the previous completed candle. Use Requested Order Price for the fill price.
Performance may already influence Bayesian or Kelly sizing, so using it for
ranking can give the same evidence additional weight. See
[Portfolio Backtesting](portfolio-backtesting.md) for authoritative comparator
behavior.

## Chart, Trades, Events, and Overview

These windows share the scope selected in **Portfolios**. Selecting a
Single-Asset child selects its parent Portfolio and that Strategy setup within
a System–Asset run. Expanded Portfolio rows use Single-Asset scope, restoring
the last selected child or choosing the first valid child when necessary.
Collapsed rows use Portfolio scope and retain their child selection for
reopening. Clicking a row selects that Portfolio with
the context determined by its expansion state. If no valid child exists, the
Portfolio uses Portfolio scope.

Portfolio scope shows equity and drawdown in Chart, aggregate Trades and Events,
and the Portfolio Overview. Portfolio Trades places open trades first, followed
by closed trades in descending close-time order. Events uses newest-first time
order and retains execution order within equal timestamps.

In either chart scope, hover over a plot to inspect that timestamp across
subplots. Click or tap to pin it. Click or tap again, or choose **Clear pin**
from the chart menu. Right-click or press and hold on the chart to open the
menu. It also offers **Fit all bars**, **Follow latest bars**,
and **Reset row heights**. Drag the divider between plots to resize them.
Drawdown and P&L Drawdown keep 0% at the bottom of the Y-axis when you zoom.
The Equity legend shows the amount and its percentage of Portfolio initial
capital for the inspected timestamp.

In the Single-Asset Chart, all visible plots shade the periods when the Asset
was outside the selected System's Watchlist. Shading covers the time before the
Asset first joins and each gap from removal to re-addition. If the Asset never
rejoins, shading continues to the end of the chart. Vertical lines use distinct
styles for additions and removals. When there is no candle on an effective date,
its line appears between candles. Hover over a line to see the Watchlist, action,
and effective date. [Watchlist membership rules](portfolio-backtesting.md#watchlist-membership)

The Single-Asset Chart's top plot selector offers Equity and Drawdown for the
Portfolio, and Net P&L and P&L Drawdown for the selected setup. The Net P&L legend
shows the amount and the percentage of Portfolio initial capital. P&L Drawdown
shows the drop from the running peak of that percentage.
Overview shows that child's actual trade performance, including net P&L,
trade statistics, return on deployed capital, and contribution to Portfolio
return. Trades can switch between actual shared-capital executions and
hypothetical Strategy activity in both scopes. See
[Getting Started](getting-started.md#8-run-and-inspect) for return definitions
and [Results and Accounting](results.md) for accounting details.

## Notes

- Strategies imports and exports Strategy JSON. Watchlists imports Watchlist
  JSON. Use `.pludux` to open and save the complete workspace.
- When a label is not explicitly verified above, follow the current GUI prompt.

## Related docs

- [Getting Started](getting-started.md)
- [CSV Data](data-csv.md)
- [Portfolio Backtesting](portfolio-backtesting.md)
- [Resources and Workflows](resources-and-workflows.md)
- [Workspace Persistence](persistence.md)
