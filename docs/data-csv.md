# CSV Data

Pludux imports market data into **Assets** and dated, tagged records into
**Calls** from separate CSV files.

Reimporting a CSV replaces the history of the matching Asset. Pludux trims the
name and matches it case-sensitively. If an older workspace has multiple
matching Assets, the first one in the workspace's Assets list receives the
new history. Its watchlist references and OHLCV mappings are preserved.
Desktop and browser imports use the full filename, including its extension.
To refresh an older Asset named `BTC` in place, rename it to `BTC.csv` before
importing that file.

## Verified behavior

- The first column is read as the date/time field.
- Remaining columns are loaded as numeric series.
- Use `NaN` in the Open field to mark a missing opening price. A Watchlist
  removal can use that candle's Close. [Watchlist execution](portfolio-backtesting.md#watchlist-membership)
- The date column may be a numeric timestamp or one of these exact text forms:
  `YYYY-MM-DD`, `YYYY-MM-DDThh:mm`, or `YYYY-MM-DD hh:mm`, optionally followed
  by `:ss`, a fractional-second suffix, and `Z` or `+hh:mm`/`-hh:mm`.
- If the loaded data is in reverse chronological order, the series is reversed
  before being stored.
- Pludux does not repair arbitrary out-of-order timestamps.
- Portfolio timelines require finite, strictly increasing timestamps.
- The Asset editor lets you map the OHLCV field names used by the importer.

## Asset editor mapping

The Asset editor shows explicit fields for:

- Name
- Open price
- High price
- Low price
- Close price
- Volume

The editor text says to enter the exact column headers and notes that header
matching is case-sensitive.

## Practical guidance

If your CSV uses different column names, adjust the field mapping in the GUI to
match the file exactly. Where the file format is not verified here, follow the
current importer/editor prompts rather than guessing labels.

Numeric timestamps are stored as supplied. Parsed text timestamps pass through
the platform C time conversion, and chart labels use the application's local
display timezone. Therefore, use one explicit convention throughout a dataset,
verify an imported candle's displayed time, and do not infer that a `Z` suffix
makes every GUI label display in UTC. The importer reverses the whole dataset
only when the final timestamp is earlier than the first; it does not sort or
deduplicate mixed-order rows.

## Calls CSV

In **Calls**, select **Import New Call** and choose a CSV file with a header
row. To reimport, select the Call and choose **Replace Records**. Map
**Datetime** and **Asset**. Optionally map a **Tag** column. Unmapped tags
and blank Tag cells produce records with an empty Tag.

Both import actions sort records by Datetime from latest to earliest. Rows
with the same Datetime keep their order from the CSV, regardless of Asset or
Tag. Replacing records restarts affected portfolios if the resulting record
sequence differs from the saved Call.

Review **Asset Resolution** for each distinct name in the Asset column.
Pludux tries an exact workspace Asset name first, then a unique name that
contains the CSV name. For example, `ABC` can resolve to `ABC.csv`. Use the
Asset picker for missing or ambiguous matches. Each name needs a link before
you save. If two rows resolve to the same Asset, Datetime, and Tag, Pludux
reports both CSV row numbers.

**Import New Call** starts with every named CSV column outside the Datetime,
Asset, and Tag mappings selected for each tag, including **Untagged**. Uncheck
any fields you want to omit. The CSV headers become field names. Use the same
timestamp convention as the market data. Select the resulting Call in the
**Systems** editor. A System uses the Asset links with its Watchlist membership
on each date.
[Calls resource and mapping rules](resources-and-workflows.md#calls)

Records from older named Calls and records linked to deleted Assets show
**Dangling Asset**. They keep their original values and do not supply System
signals until repaired. Choose **Resolve Assets** in Calls to link saved
records without the CSV, or choose **Replace Records** to reimport and link
the replacement records.

### Backtest calls with two stop alternatives

Suppose the Watchlist contains daily OHLCV data for `ABC.csv` and `XYZ.csv`.
The `SL1 Distance`, `SL2 Distance`, and `TP Distance` columns in this example
are distances from the fill price, in Asset price units.

```csv
Date,Symbol,Tag,Entry Low,Entry High,SL1 Distance,SL2 Distance,TP Distance,Score
2025-01-06,ABC.csv,Buy,100,103,4,6,8,
2025-01-06,ABC.csv,Research,,,,,,0
2025-01-07,XYZ.csv,Buy,170,172,5,7,10,
2025-01-08,ABC.csv,Sell,,,,,,
```

1. Import the CSV as a named Call. Map `Date` to Datetime, `Symbol` to Asset, and
   `Tag` to Tag. Uncheck fields so `Buy` keeps both bounds and all three
   distances, `Research` keeps `Score`, and `Sell` has no fields.
2. Import the long Strategy below. Its Signal checks for a `Buy` record and
   compares the candle open with both mapped bounds. Price is **Open** with
   **Asset Lookback** 0. The Strategy sets a one-R stop and uses a mapped
   take-profit distance.
3. In **Systems**, select the Call and choose the Strategy in Main. Under
   the `Buy` tag, map `entry_low` and `entry_high` to `Entry Low` and `Entry
   High`, `risk_distance` to `SL1 Distance`, and `target_distance` to `TP
   Distance`. Run the Portfolio. To compare the alternative stop, map
   `risk_distance` to `SL2 Distance` and rerun with the same Portfolio settings.

```json
{
  "version": 1,
  "positions": {
    "long": {
      "entry": {
        "signal": {
          "method": "LOGIC.ALL_OF",
          "params": {
            "items": [
              { "method": "CALL.MATCHES", "params": { "tag": "Buy" } },
              {
                "method": "COMPARISON.GREATER_EQUAL",
                "params": {
                  "target": "MARKET_DATA.OPEN",
                  "threshold": { "method": "CALL.FIELD", "params": { "tag": "Buy", "field": "entry_low" } }
                }
              },
              {
                "method": "COMPARISON.LESS_EQUAL",
                "params": {
                  "target": "MARKET_DATA.OPEN",
                  "threshold": { "method": "CALL.FIELD", "params": { "tag": "Buy", "field": "entry_high" } }
                }
              }
            ]
          }
        },
        "price": "MARKET_DATA.OPEN",
        "assetLookback": 0
      },
      "riskDistance": {
        "method": "RISK_DISTANCE.AMOUNT",
        "params": {
          "amount": { "method": "CALL.FIELD", "params": { "tag": "Buy", "field": "risk_distance" } }
        }
      },
      "stopLosses": {
        "rules": [{ "enabled": true, "stopPrice": { "method": "STOP_LOSS.ONE_R" } }]
      },
      "takeProfits": {
        "rules": [{
          "enabled": true,
          "targetPrice": {
            "method": "TAKE_PROFIT.AMOUNT",
            "params": {
              "amount": { "method": "CALL.FIELD", "params": { "tag": "Buy", "field": "target_distance" } }
            }
          }
        }]
      }
    },
    "short": false
  }
}
```

If `ABC.csv` opens at 101 on January 6 and the Portfolio admits the order,
entry is at 101, with a stop at 97 and a target at 109. An `XYZ.csv` open of
174 on January 7 fails the Signal's upper bound. The Strategy checks the
range at the open. [Call entries](execution.md#call-entries)

### Close a position from a later Call

Use the `Sell` tag in the CSV to close the position. This rule needs only the
tag match, so the `Sell` record can have zero fields. Add the rule to
`positions.long.exits.rules`.

```json
{
  "enabled": true,
  "signal": { "method": "CALL.MATCHES", "params": { "tag": "Sell" } },
  "price": "MARKET_DATA.CLOSE",
  "assetLookback": 0,
  "reduce": 1
}
```

If `ABC.csv` still has an open long position on January 8, the rule closes it
at that candle's close. The stop and target rules use **Automatic** to read
the original `Buy` record while the position is open. To use a field from
the later `Sell` record in the exit Signal, map it in the setup and select
**Current Candle** as the field source. [Call Record values](nodes.md#call-record-values)

## Related docs

- [Getting Started](getting-started.md)
- [GUI Guide](gui-guide.md)
- [Core Concepts](concepts.md)
