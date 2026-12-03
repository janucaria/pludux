# Pludux tick size methods

Let users move or round Strategy prices on a Market’s configured tick grid. The first version works directly with adjusted OHLC and is opt-in through price expressions.

## In scope

- Give each Market a base tick size and optional bands. Each band starts at its inclusive threshold and lasts up to the next threshold. Accept bands in any input order and reject duplicate thresholds. Tick sizes and thresholds can be fractional or zero. Sizes can rise or fall and must be finite and nonnegative. Thresholds must be finite.
- Add **Move Price by Ticks** and three rounding methods for down, up, and nearest. Movement takes a signed whole number of ticks and follows adjacent valid prices. A price is on the grid when it is a multiple of the positive tick size in the band where it lands. At an off-grid starting price, the first valid price in the requested direction counts as one tick.
- A zero-size band leaves a price unchanged when a method starts there. Movement stops at the last reachable price when the next step would enter a zero-size band. A base of zero with no bands is the default for existing Markets.
- Apply Pludux’s existing custom-price rules when a tick method wraps Open or Close. For example, if the candle opens at Rp500, moving Open up one tick sets a custom price of Rp505 that the candle must reach. See [Execution and Position Lifecycle](execution.md#signal-prices-and-asset-lookback).
- Keep tick handling in the methods users choose. A Market table by itself leaves existing Strategy expressions, imported prices, and fills as they are.

For IDX, the grid is `Rp496 → Rp498 → Rp500 → Rp505` around Rp500. Moving up one tick from Rp498 gives Rp500, and moving back down gives Rp498.

## Implementation outline

1. Add the base size and bands to the Market editor and saved Market data. Verify that existing workspaces load with a zero base and that save and reload preserve fractional and zero values.
2. Implement and test price rounding and movement in the Market grid. Cover IDX boundaries in both directions, decimal values, off-grid inputs, unsorted bands, decreasing sizes, duplicate thresholds, and zero-size ranges.
3. Expose the methods in the Strategy expression editor. Use the Portfolio’s Market in both actual and hypothetical price evaluation. Test that a wrapped Open and Close use the existing custom-price rules and that existing strategies still produce the same fills.
4. Update the Market and node documentation. Run focused tests and then the affected backtest suite with the configured MSVC build.

## Deferred

- Raw-price execution, split-event accounting, and historical exchange price and lot validation.
