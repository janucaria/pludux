# Workspace Persistence

Pludux can import Asset history and tagged Calls from CSV. Strategy JSON
exchanges one Strategy. A `.pludux` file saves workspace resources, their
settings, and the GUI layout and selections.

## Workspace content

A workspace currently has this conceptual root:

```json
{
  "pludux": {
    "$version": "<application version>",
    "store": {},
    "documentState": {},
    "viewState": {}
  }
}
```

`store` contains arenas for Assets, Calls, Watchlists, Strategies, Profiles,
Systems, Markets, Brokers, and Portfolios. References use slot and generation
metadata so a deleted slot cannot silently become another object. Systems store
their Profile reference, Main and alternate setups, performance settings, and
an optional Call reference. Each setup stores its Strategy reference, input
overrides, Entry Filter, and `CALL.FIELD` mappings by Tag and logical field.
The workspace embeds Asset history and each named Call with its records.
Each record's numeric fields are stored as JSON numbers or as `null` for
`NaN`. Pludux restores numeric fields as double-precision numbers and `null`
as `NaN`.

Desktop and Web use the same workspace format. Resource slot and value indices,
stored counts, and Strategy indices are unsigned 32-bit integers. Valid slot
indices range from 0 to 4,294,967,294. Handle and arena slot generations are
unsigned 64-bit integers. An unset optional resource reference is saved as JSON
`null`. This includes unset selections in `viewState`.

`documentState` stores the workspace's ordered resource handles. `viewState`
stores the GUI layout and selections. The backtest library reads the workspace
and can carry the view data through a save. The GUI interprets that data.
Prefer editing `.pludux` files through the GUI.

If an optional resource field is absent, Pludux uses the default for that
resource. This applies to names, references, collections, settings, limits,
fees, and sizing configuration. `viewState` and each of its fields are also
optional and use fresh-state defaults. The reader ignores unknown properties.

Each Portfolio saves its Intrabar Path with the workspace. A Portfolio that
lacks the field uses **Candle Direction**. The Portfolio setting controls every
Strategy in the run. [Intrabar Path](execution.md#intrabar-path)

Portfolio Strategy selections retain their last child while Portfolio scope is
active. Saving and reopening preserves that remembered child. A selection's
optional `active` field defaults to `true`.

The workspace requires `pludux`, `$version`, `store`, `documentState`, the store
descriptor and arena bookkeeping, and the resource collections and document
handle lists. Optional resource references and missing Call field values
accept `null`. A file with the wrong JSON type, an invalid enum or method name,
a fractional value in an integer field, a negative value in an unsigned field,
or a number outside its allowed range is rejected. Workspace files use strict
JSON and reject comments and trailing commas.

Named Call records store the original Asset label and, when linked, an Asset
handle. A record with a missing or deleted Asset link shows **Dangling Asset**.
Use **Resolve Assets** in Calls to link the record.

The required `$version` string records the application version that saved the
workspace. The reader applies the same rules to every version string.
Portfolio result timelines exist only in memory. After reopening a workspace,
a Portfolio run calculates its results from the saved inputs. During a session,
edits to input resources invalidate affected results. For example,
replacing a Call's records restarts each Portfolio with a System that selects
that Call.

Saving always writes the complete canonical current format, regardless of
which optional fields were omitted from the loaded file.

## Open and save

The toolbar provides **Open**, **Save**, **Undo**, **Redo**, and **About**.
Opening another workspace prompts before discarding an active draft. A new
workspace receives a timestamped `.pludux` name on first save. Native builds use
the platform file dialog; browser builds use upload/download.

Keep source CSV and exported Strategy JSON under version control for
reproducible inputs.

See [Strategy JSON](strategy-json.md) and [CSV Data](data-csv.md) for exchange formats.
