# Execution and Position Lifecycle

This page describes the lifecycle configured by a Strategy, System, and
Portfolio. [Portfolio Backtesting](portfolio-backtesting.md) remains
authoritative for portfolio clock and valuation behavior.

## Intrabar Path

Set **Intrabar Path** in the Portfolio editor. The Portfolio applies the same
rule to each Asset candle across its Systems and Strategy setups, including
hypothetical trades. The rule supplies a deterministic price sequence from
each candle's OHLC prices for custom entries, signal exits, pyramiding, stop
losses, trailing stops, and take profits.

- **Low First** follows open → low → high → close.
- **High First** follows open → high → low → close.
- **Candle Direction** follows Low First on an up candle and High First on a
  down candle. A doji visits the extreme nearest the open first, with ties
  going to the low.

**Candle Direction** is the default for new Portfolios and older workspaces
that have no Portfolio Intrabar Path setting.

If the open gaps through a pending stop or target, the first reachable price on
the path can be the open rather than the configured level. Pludux has no
separate slippage model.

## Signal prices and Asset Lookback

Signal entries, signal exits, and pyramiding each use **Price** and **Asset
Lookback**. They evaluate the Signal at the execution phase. Asset Lookback
shifts only the Signal's Asset data and indicators. A value of 0 reads the
execution candle, and 1 reads the Asset's previous real candle. Calls,
position state, and account state use the current decision context.

With **Open** and Asset Lookback 0, the Signal can use the current open and
matching Call Records. Unfinished fields such as the current high, low, close,
and volume return missing values. Use Asset Lookback 1 to read the previous
completed candle at the open. A timestamp where only another Asset has a
candle does not count toward the lookback.

**Price** uses the standard Strategy method editor. The **Open** and **Close**
methods used directly fill at the corresponding event of the execution candle.
A price from another method must fall within that candle's low–high range,
including the endpoints. When the rule is eligible, it can fill at the first
touch along the Portfolio's Intrabar Path. If the candle misses the price, the
attempt ends with that candle.

Set **Price** to **Price In Range** to use the execution candle's open when it
lies within two price bounds, or the first boundary the candle reaches when the
open lies outside the range. For bounds of 95 and 105, an open of 100 gives a
price of 100. An open of 110 gives a price of 105 if the candle reaches 105. A
candle that stays above 105 gives `NaN` and supplies no fill price. If one
bound evaluates to `NaN`, the other is used as a single price level. The usual
custom Price rules determine when an eligible order can fill along the
Portfolio's Intrabar Path.
[Price In Range](nodes.md#market-account-and-reusable-values)

The expression can use completed OHLC values for the Asset's current candle.
If `Close × 0.95` returns 95 and the candle touched 95 earlier, a qualifying
rule can fill at that earlier touch. For a custom Price, a Signal with Asset
Lookback 0 can use the execution candle's completed Asset data. Sizing,
filters, ranking, and protective orders still use data visible in the
execution phase. New signal rules default to Open with Asset Lookback 1.

Use bounds known at the open, such as constants, Call Record values, or
expressions based on completed prior candles, to model **Price In Range**
without looking ahead to the execution candle's high, low, or close.

## Initial entries

The active setup evaluates its Strategy signal, entry price, and risk distance.
The System's Profile sizes the Requested Order and the setup's Entry Filter
decides whether to submit it. The Portfolio ranks fresh requests with its
comparators and admits them while capital and capacity permit. Complete ties
use System order and then Watchlist Asset order.

**Price Exits Start** sets when the position's stop losses, trailing stops,
and take profits become active. **Current Bar** starts them after the fill,
so they can act on the remaining path of the entry candle. **Next Bar** starts
them at the Asset's next real open. Both settings use the same entry rule and
the same stop, target, and trailing calculations.

New signal entries use Open, Asset Lookback 1, and Current Bar. Strategies
saved with **Next Open** use the same settings. Strategies saved with
**Current Close** use Close, Asset Lookback 0, and Next Bar.

### Call entries

Use **Call Matches** (`CALL.MATCHES`) with a Tag in an entry Signal. It checks
the System's selected Call for a record with the execution candle's exact
Asset and Datetime and the configured Tag. Use an empty Tag to select untagged
records. Use **Call Field** (`CALL.FIELD`) with the tag and a logical field
name to add conditions on mapped data, such as checking the open against a
range.

To enter at the open when a `Buy` record and a previous-candle indicator both
qualify, set Price to **Open** and Asset Lookback to 1. The record comes from
the execution candle. An entry that only checks a current record can use Open
and Asset Lookback 0, including on the first real candle.

A Call signal goes through the usual setup activation, sizing, Entry Filter,
and Portfolio admission. Opposing entry signals at the same open follow the
usual Strategy entry order. When either a Call branch or a breakout branch can
qualify an entry, the position retains the record if the Call branch qualifies,
even if the breakout also qualifies. The setup that opens the position can use
its retained Call values for pyramids and exits until closure. [Call Record values](nodes.md#call-record-values)

## Exits and reductions

Signal exits, stop losses, and take profits are evaluated in configured order.
An exit may be **Simultaneous** or **After Previous**; the latter is not eligible
until the preceding configured exit has completed. A reduction is in `(0, 1]`.
A partial fill reduces position quantity; a full reduction closes it.

Each signal exit rule has its own **Price** and **Asset Lookback**. It
evaluates against the position open in its execution phase. An **After
Previous** signal exit can fill on a later touch in the same candle after its
preceding exit completes.
For a position opened during the candle, custom signal exits and pyramids can
use the path from the fill onward. A position first opened at the close can use
those actions starting on the next candle.
[Signal prices and Asset Lookback](#signal-prices-and-asset-lookback)

Use `CALL.MATCHES` in a signal exit to check for a tag such as `Sell` on the
execution candle. A rule with **Price** set to **Close** and **Asset Lookback**
set to 0 can reduce or close the open position on that candle. Use **Call
Field** with **Call record** set to **Current Candle** if the exit needs a value
from that record. The Strategy defines the action, price, and reduction.
[Worked Call exit example](data-csv.md#close-a-position-from-a-later-call)

Along a price segment, the closest reachable level fills first. Equal-price
ties prefer a stop over a target, then the lower configured rule index. At an
opening gap, all already-marketable price exits fill at the actual open with
the same stop-before-target/index priority. Partial reductions can expose the
next eligible rule, so processing continues until no immediate trigger remains
or the position closes.

Stops and targets can reference **Initial Entry Price**, **Latest Entry Price**,
or **Average Price**. This choice changes levels after adding layers. A trailing
stop moves only in the favorable direction and never loosens once established.

## Pyramiding

Pyramiding adds to an existing position up to the Strategy's maximum layers.
It uses its own Signal, **Price**, and **Asset Lookback**. **Every Evaluation**
may trigger again after cooldown. **After False** also requires the signal to
become false before rearming. The cooldown and the limit of one addition per
bar apply at every lookback and price. [Signal prices and Asset Lookback](#signal-prices-and-asset-lookback)

The frozen unit quantity is established by the initial executed entry for
Strategy-driven layer sizing. Fresh-entry Profile sizing and Entry Filter are not
rerun for pyramid additions, although the resulting pyramid request still joins
the applicable Portfolio ranking phase and faces cash/capacity checks.

After an added layer, stop/target levels are reevaluated. Favorable and
unfavorable additions have separate reference choices: latest fill,
quantity-weighted average, or initial entry. Existing trailing stops ratchet in
the favorable direction and never loosen during this update.

## Alternate Strategies

At each entry phase, a System considers its Main Strategy first, followed by
its Alternate Strategies in setup order. Each alternate has two activation
options.

- **Always** lets the alternate act on its own fresh entry signal, even when
  the preceding Strategy has no signal.
- **Failsafe** also requires the preceding Strategy's Entry Filter to have
  rejected the initial entry for a theoretical position that is still open.

Both options require a fresh signal from the alternate when it is eligible
to enter. Theoretical positions run independently of Portfolio admission.

Each Strategy setup keeps its own hypothetical session and Strategy Performance
history, but an expanded System × Asset backtest has only one real execution
position. An active owner blocks another Strategy from opening a competing real
position. Once admitted, the actual trade remains attributed to the setup
that opened it until closure, even if the alternate's eligibility later changes.

## Portfolio event order

The Portfolio processes the union of all real Asset timestamps. At each open,
modeled touch, or close, it settles existing exits before ranking competing
entries at that point. Last-known prices are used only for valuation where the
authoritative portfolio document permits them. [Synchronized Execution](portfolio-backtesting.md#synchronized-execution)

Strategy Performance is theoretical Strategy state and is distinct from actual
Portfolio trade results. That distinction is important for Entry Filters,
Alternate Strategies, and Bayesian Kelly sizing.
