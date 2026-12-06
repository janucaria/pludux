module;

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <string_view>

export module pludux.backtest:price_in_range_node;

import pludux;
import :backtest_method_context;

export namespace pludux::backtest {

struct PriceInRangeNode {
  StrategyNode first;
  StrategyNode second;

  auto operator==(const PriceInRangeNode&) const -> bool = default;
};

struct PriceInRangeMethod {
  StrategyMethod first;
  StrategyMethod second;

  auto operator==(const PriceInRangeMethod&) const -> bool = default;
};

inline auto hash_series_method(const PriceInRangeMethod& method) -> std::size_t
{
  return std::hash<std::string_view>{}("pludux.backtest.PriceInRangeMethod") ^
         (hash_series_method(method.first) << 1) ^
         (hash_series_method(method.second) << 2);
}

inline auto pludux_tag_invoke(EvaluateSeriesMethod,
                              const PriceInRangeMethod& method,
                              AssetSnapshot candle,
                              BacktestMethodContext context) -> double
{
  constexpr auto missing = std::numeric_limits<double>::quiet_NaN();
  if(candle.size() == 0)
    return missing;

  const auto open = candle.open();
  auto first = evaluate_series_method(method.first, candle, context);
  auto second = evaluate_series_method(method.second, candle, context);
  if(std::isnan(first))
    first = second;
  if(std::isnan(second))
    second = first;
  if(!std::isfinite(open) || !std::isfinite(first) || !std::isfinite(second))
    return missing;

  const auto [lower, upper] = std::minmax(first, second);
  // From outside the range, the path must reach the nearer bound first.
  if(open < lower) {
    const auto high = candle.high();
    return std::isfinite(high) && lower <= high ? lower : missing;
  }
  if(open > upper) {
    const auto low = candle.low();
    return std::isfinite(low) && low <= upper ? upper : missing;
  }
  return open;
}

inline auto pludux_tag_invoke(NodeToErasedMethod<BacktestMethodContext>,
                              const PriceInRangeNode& node,
                              NodeToErasedMethodContext& context)
 -> StrategyMethod
{
  return StrategyMethod{PriceInRangeMethod{
   node_to_erased_method<BacktestMethodContext>(node.first, context),
   node_to_erased_method<BacktestMethodContext>(node.second, context)}};
}

} // namespace pludux::backtest
