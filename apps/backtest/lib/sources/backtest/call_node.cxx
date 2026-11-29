module;

#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

export module pludux.backtest:call_node;

import pludux;
import :backtest_method_context;

export namespace pludux::backtest {

struct CallMatchesNode {
  std::string tag;

  auto operator==(const CallMatchesNode&) const -> bool = default;
};

inline auto hash_series_method(const CallMatchesNode& node) noexcept
 -> std::size_t
{
  return std::hash<std::string_view>{}("pludux.backtest.CallMatchesNode") ^
         std::hash<std::string>{}(node.tag);
}

inline auto pludux_tag_invoke(EvaluateSeriesMethod,
                              const CallMatchesNode& node,
                              AssetSnapshot snapshot,
                              BacktestMethodContext context) noexcept -> double
{
  return context.call_matches(node.tag, snapshot);
}

inline auto pludux_tag_invoke(NodeToErasedMethod<BacktestMethodContext>,
                              CallMatchesNode node,
                              NodeToErasedMethodContext&) -> StrategyMethod
{
  return StrategyMethod{node};
}

class CallNode {
public:
  using Representation = NumericInputNode::ValueRepresentation;
  enum class Source { Automatic, CurrentCandle };

  explicit CallNode(std::string tag = {},
                    std::string field = {},
                    Representation representation = Representation::Decimal,
                    Source source = Source::Automatic)
  : tag_{std::move(tag)}
  , field_{std::move(field)}
  , representation_{representation}
  , source_{source}
  {
  }

  auto operator==(const CallNode&) const -> bool = default;
  auto tag() const noexcept -> const std::string&
  {
    return tag_;
  }
  void tag(std::string value)
  {
    tag_ = std::move(value);
  }
  auto field() const noexcept -> const std::string&
  {
    return field_;
  }
  void field(std::string value)
  {
    field_ = std::move(value);
  }
  auto representation() const noexcept -> Representation
  {
    return representation_;
  }
  void representation(Representation value) noexcept
  {
    representation_ = value;
  }

  auto source() const noexcept -> Source
  {
    return source_;
  }
  void source(Source value) noexcept
  {
    source_ = value;
  }

private:
  std::string tag_;
  std::string field_;
  Representation representation_;
  Source source_;
};

inline auto hash_series_method(const CallNode& node) noexcept -> std::size_t
{
  return std::hash<std::string_view>{}("pludux.backtest.CallNode") ^
         (std::hash<std::string>{}(node.tag()) << 1) ^
         std::hash<std::string>{}(node.field()) ^
         static_cast<std::size_t>(node.representation()) ^
         (static_cast<std::size_t>(node.source()) << 2);
}

inline auto pludux_tag_invoke(EvaluateSeriesMethod,
                              const CallNode& node,
                              AssetSnapshot snapshot,
                              BacktestMethodContext context) noexcept -> double
{
  const auto raw =
   context.call_value(node.tag(),
                      node.field(),
                      snapshot,
                      node.source() == CallNode::Source::CurrentCandle);
  return std::isfinite(raw)
          ? resolve_numeric_input_value(raw, node.representation())
          : raw;
}

inline auto pludux_tag_invoke(NodeToErasedMethod<BacktestMethodContext>,
                              const CallNode& node,
                              NodeToErasedMethodContext&) -> StrategyMethod
{
  return StrategyMethod{node};
}

} // namespace pludux::backtest
