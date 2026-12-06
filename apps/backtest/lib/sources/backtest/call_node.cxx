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
  auto tag(this const CallNode& self) noexcept -> const std::string&
  {
    return self.tag_;
  }
  void tag(this CallNode& self, std::string value)
  {
    self.tag_ = std::move(value);
  }
  auto field(this const CallNode& self) noexcept -> const std::string&
  {
    return self.field_;
  }
  void field(this CallNode& self, std::string value)
  {
    self.field_ = std::move(value);
  }
  auto representation(this const CallNode& self) noexcept -> Representation
  {
    return self.representation_;
  }
  void representation(this CallNode& self, Representation value) noexcept
  {
    self.representation_ = value;
  }

  auto source(this const CallNode& self) noexcept -> Source
  {
    return self.source_;
  }
  void source(this CallNode& self, Source value) noexcept
  {
    self.source_ = value;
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
