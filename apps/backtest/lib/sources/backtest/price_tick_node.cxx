module;

#include <array>
#include <cstddef>
#include <functional>
#include <limits>
#include <string_view>

export module pludux.backtest:price_tick_node;

import pludux;
import :backtest_method_context;
import :market;

export namespace pludux::backtest {

enum class PriceTickOperation { RoundDown, RoundUp, RoundNearest, Move };

inline constexpr auto price_tick_operations =
 std::array{PriceTickOperation::RoundDown,
            PriceTickOperation::RoundUp,
            PriceTickOperation::RoundNearest,
            PriceTickOperation::Move};

inline constexpr auto price_tick_node_id(PriceTickOperation operation) -> const
 char*
{
  switch(operation) {
  case PriceTickOperation::RoundDown:
    return "MARKET.ROUND_PRICE_DOWN_TO_TICK";
  case PriceTickOperation::RoundUp:
    return "MARKET.ROUND_PRICE_UP_TO_TICK";
  case PriceTickOperation::RoundNearest:
    return "MARKET.ROUND_PRICE_TO_NEAREST_TICK";
  case PriceTickOperation::Move:
    return "MARKET.MOVE_PRICE_BY_TICKS";
  }
  return "";
}

inline constexpr auto price_tick_node_title(PriceTickOperation operation)
 -> const char*
{
  switch(operation) {
  case PriceTickOperation::RoundDown:
    return "Round Price Down to Tick";
  case PriceTickOperation::RoundUp:
    return "Round Price Up to Tick";
  case PriceTickOperation::RoundNearest:
    return "Round Price to Nearest Tick";
  case PriceTickOperation::Move:
    return "Move Price by Ticks";
  }
  return "";
}

struct PriceTickNode {
  PriceTickOperation operation;
  StrategyNode price;
  StrategyNode ticks{ValueNode{0.0}};
  auto operator==(const PriceTickNode&) const -> bool = default;
};

struct PriceTickMethod {
  PriceTickOperation operation;
  StrategyMethod price;
  StrategyMethod ticks;
  auto operator==(const PriceTickMethod&) const -> bool = default;
};

inline auto hash_series_method(const PriceTickMethod& method) -> std::size_t
{
  return std::hash<std::string_view>{}(price_tick_node_id(method.operation)) ^
         (hash_series_method(method.price) << 1) ^
         (hash_series_method(method.ticks) << 2);
}

inline auto pludux_tag_invoke(EvaluateSeriesMethod,
                              const PriceTickMethod& method,
                              AssetSnapshot candle,
                              const BacktestMethodContext& context) -> double
{
  const auto price = evaluate_series_method(method.price, candle, context);
  const auto& market = context.market();
  switch(method.operation) {
  case PriceTickOperation::RoundDown:
    return market.round_price_down_to_tick(price);
  case PriceTickOperation::RoundUp:
    return market.round_price_up_to_tick(price);
  case PriceTickOperation::RoundNearest:
    return market.round_price_to_nearest_tick(price);
  case PriceTickOperation::Move:
    return market.move_price_by_ticks(
     price, evaluate_series_method(method.ticks, candle, context));
  }
  return std::numeric_limits<double>::quiet_NaN();
}

inline auto pludux_tag_invoke(NodeToErasedMethod<BacktestMethodContext>,
                              const PriceTickNode& node,
                              NodeToErasedMethodContext& context)
 -> StrategyMethod
{
  return StrategyMethod{PriceTickMethod{
   node.operation,
   node_to_erased_method<BacktestMethodContext>(node.price, context),
   node_to_erased_method<BacktestMethodContext>(node.ticks, context)}};
}

} // namespace pludux::backtest
