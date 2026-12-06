module;
#include <algorithm>
#include <array>
#include <cfloat>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "pludux_icons.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

export module pludux.apps.backtest:ui.node_editor;

import pludux.backtest;
import :ui.widgets;

namespace pludux::apps {
namespace {

using pludux::backtest::AveragePriceNode;
using pludux::backtest::DrawdownAdjustedQuantityLimitNode;
using pludux::backtest::DrawdownAdjustedQuantityNode;
using pludux::backtest::DrawdownNode;
using pludux::backtest::EquityNode;
using pludux::backtest::EquityPercentNode;
using pludux::backtest::EstimatedEntryFeeNode;
using pludux::backtest::EstimatedOneRExitFeeNode;
using pludux::backtest::FrozenUnitQuantityNode;
using pludux::backtest::InitialEntryPriceNode;
using pludux::backtest::IsPyramidingOrderNode;
using pludux::backtest::LatestEntryPriceNode;
using pludux::backtest::PositionDirectionNode;
using pludux::backtest::PositionRMultipleNode;
using pludux::backtest::PyramidingLayerNode;
using pludux::backtest::RawRequestedQuantityLimitNode;
using pludux::backtest::RawRequestedQuantityNode;
using pludux::backtest::RequestedCostNode;
using pludux::backtest::RequestedNotionalNode;
using pludux::backtest::RequestedOrderDirectionNode;
using pludux::backtest::RequestedOrderPriceNode;
using pludux::backtest::RequestedOrderRiskDistanceNode;
using pludux::backtest::RequestedPriceRiskNode;
using pludux::backtest::RequestedQuantityNode;
using pludux::backtest::RequestedRiskWithFeesNode;
using pludux::backtest::RiskDistanceAmountNode;
using pludux::backtest::RiskDistanceAtrNode;
using pludux::backtest::RiskDistancePercentNode;
using pludux::backtest::Sl1RNode;
using pludux::backtest::SlAmountNode;
using pludux::backtest::SlAtrNode;
using pludux::backtest::SlPercentNode;
using pludux::backtest::SlRMultipleNode;
using pludux::backtest::StopTargetRefPriceNode;
using pludux::backtest::StrategyPerformanceMetric;
using pludux::backtest::StrategyPerformanceNode;
using pludux::backtest::TpAmountNode;
using pludux::backtest::TpAtrNode;
using pludux::backtest::TpPercentNode;
using pludux::backtest::TpRMultipleNode;

using StrategyContext = backtest::BacktestMethodContext;
using EntryContext = backtest::EntryFilterMethodContext;
using ComparatorContext = backtest::RequestedOrderMethodContext;

struct RenderNodeTag {};

template<typename... TNodes>
struct RenderNode {
  template<typename TContext, typename TVisitor>
  static auto visit(ErasedNode<TContext>& node, TVisitor&& visitor) -> bool
  {
    const auto try_node = [&]<typename TNode> {
      if(auto* concrete = node_cast<TNode>(node)) {
        visitor(*concrete);
        return true;
      }
      return false;
    };
    return (try_node.template operator()<TNodes>() || ...);
  }

  template<typename TContext, typename TEditor>
  auto operator()(this const RenderNode&,
                  ErasedNode<TContext>& node,
                  TEditor& editor) -> bool
  {
    auto changed = false;
    const auto matched = visit(node, [&](auto& concrete) {
      changed = pludux_tag_invoke(RenderNodeTag{}, editor, concrete);
    });
    if(!matched) {
      ImGui::TextUnformatted("Unsupported node");
    }
    return changed;
  }
};

template<typename TContext, typename... TLeaves>
using NumericRenderer = RenderNode<TLeaves...,
                                   LookbackNode<TContext>,
                                   AddNode<TContext>,
                                   SubtractNode<TContext>,
                                   MultiplyNode<TContext>,
                                   DivideNode<TContext>,
                                   AbsDiffNode<TContext>,
                                   MaxNode<TContext>,
                                   MinNode<TContext>,
                                   NegateNode<TContext>,
                                   AbsNode<TContext>,
                                   SqrtNode<TContext>,
                                   PositivePartNode<TContext>,
                                   NegativePartNode<TContext>>;

using StrategyRenderer = RenderNode<SelectOutputNode<StrategyContext>,
                                    SeriesNode,
                                    CloseNode,
                                    OpenNode,
                                    HighNode,
                                    LowNode,
                                    VolumeNode,
                                    ChangeNode<StrategyContext>,
                                    RequestedOrderPriceNode,
                                    RequestedOrderDirectionNode,
                                    IsPyramidingOrderNode,
                                    RawRequestedQuantityNode,
                                    RawRequestedQuantityLimitNode,
                                    DrawdownAdjustedQuantityNode,
                                    DrawdownAdjustedQuantityLimitNode,
                                    RequestedQuantityNode,
                                    RequestedNotionalNode,
                                    RequestedCostNode,
                                    EstimatedEntryFeeNode,
                                    EstimatedOneRExitFeeNode,
                                    RequestedOrderRiskDistanceNode,
                                    RequestedPriceRiskNode,
                                    RequestedRiskWithFeesNode,
                                    FrozenUnitQuantityNode,
                                    DataNode,
                                    backtest::ExternFieldNode,
                                    backtest::PriceInRangeNode,
                                    backtest::PriceTickNode,
                                    EquityNode,
                                    EquityPercentNode,
                                    DrawdownNode,
                                    ValueNode,
                                    StddevNode<StrategyContext>,
                                    BbNode<StrategyContext>,
                                    KcNode<StrategyContext>,
                                    DonchianChannelNode<StrategyContext>,
                                    SmaNode<StrategyContext>,
                                    EmaNode<StrategyContext>,
                                    WmaNode<StrategyContext>,
                                    HmaNode<StrategyContext>,
                                    RmaNode<StrategyContext>,
                                    RsiNode<StrategyContext>,
                                    RocNode<StrategyContext>,
                                    RvolNode<StrategyContext>,
                                    HighestNode<StrategyContext>,
                                    LowestNode<StrategyContext>,
                                    TrNode<StrategyContext>,
                                    MacdNode<StrategyContext>,
                                    AtrNode<StrategyContext>,
                                    StochNode<StrategyContext>,
                                    StochRsiNode<StrategyContext>,
                                    AddNode<StrategyContext>,
                                    SubtractNode<StrategyContext>,
                                    MultiplyNode<StrategyContext>,
                                    DivideNode<StrategyContext>,
                                    NegateNode<StrategyContext>,
                                    SqrtNode<StrategyContext>,
                                    PercentageNode<StrategyContext>,
                                    RiskDistanceAmountNode<StrategyContext>,
                                    RiskDistancePercentNode<StrategyContext>,
                                    RiskDistanceAtrNode<StrategyContext>,
                                    SlAmountNode<StrategyContext>,
                                    TpAmountNode<StrategyContext>,
                                    SlPercentNode<StrategyContext>,
                                    TpPercentNode<StrategyContext>,
                                    SlAtrNode<StrategyContext>,
                                    TpAtrNode<StrategyContext>,
                                    Sl1RNode,
                                    SlRMultipleNode<StrategyContext>,
                                    TpRMultipleNode<StrategyContext>,
                                    InitialEntryPriceNode,
                                    LatestEntryPriceNode,
                                    AveragePriceNode,
                                    StopTargetRefPriceNode,
                                    PositionDirectionNode,
                                    PyramidingLayerNode,
                                    PositionRMultipleNode<StrategyContext>,
                                    AbsDiffNode<StrategyContext>,
                                    AbsNode<StrategyContext>,
                                    MaxNode<StrategyContext>,
                                    MinNode<StrategyContext>,
                                    PositivePartNode<StrategyContext>,
                                    NegativePartNode<StrategyContext>,
                                    LookbackNode<StrategyContext>,
                                    backtest::CallMatchesNode,
                                    backtest::CallNode,
                                    NumericInputNode,
                                    AllOfNode<StrategyContext>,
                                    AnyOfNode<StrategyContext>,
                                    NoneOfNode<StrategyContext>,
                                    AtLeastNOfNode<StrategyContext>,
                                    AtMostNOfNode<StrategyContext>,
                                    ExactlyNOfNode<StrategyContext>,
                                    OneOfNode<StrategyContext>,
                                    TrueNode,
                                    FalseNode,
                                    LessThanNode<StrategyContext>,
                                    GreaterThanNode<StrategyContext>,
                                    LessEqualNode<StrategyContext>,
                                    GreaterEqualNode<StrategyContext>,
                                    EqualNode<StrategyContext>,
                                    NotEqualNode<StrategyContext>,
                                    CrossoverNode<StrategyContext>,
                                    CrossunderNode<StrategyContext>,
                                    LogicalNotNode<StrategyContext>,
                                    LogicalAndNode<StrategyContext>,
                                    LogicalOrNode<StrategyContext>,
                                    LogicalXorNode<StrategyContext>,
                                    AboveByNode<StrategyContext>,
                                    AboveByPercentNode<StrategyContext>,
                                    BelowByNode<StrategyContext>,
                                    BelowByPercentNode<StrategyContext>,
                                    StrategyPerformanceNode>;
using PortfolioRenderer = NumericRenderer<ComparatorContext,
                                          ValueNode,
                                          OpenNode,
                                          HighNode,
                                          LowNode,
                                          CloseNode,
                                          VolumeNode,
                                          DataNode,
                                          StrategyPerformanceNode,
                                          RequestedOrderPriceNode,
                                          RequestedOrderDirectionNode,
                                          IsPyramidingOrderNode,
                                          RawRequestedQuantityNode,
                                          RawRequestedQuantityLimitNode,
                                          DrawdownAdjustedQuantityNode,
                                          DrawdownAdjustedQuantityLimitNode,
                                          RequestedQuantityNode,
                                          RequestedNotionalNode,
                                          RequestedCostNode,
                                          EstimatedEntryFeeNode,
                                          EstimatedOneRExitFeeNode,
                                          RequestedOrderRiskDistanceNode,
                                          RequestedPriceRiskNode,
                                          RequestedRiskWithFeesNode,
                                          FrozenUnitQuantityNode>;
using EntryRenderer = RenderNode<TrueNode,
                                 FalseNode,
                                 GreaterThanNode<EntryContext>,
                                 GreaterEqualNode<EntryContext>,
                                 LessThanNode<EntryContext>,
                                 LessEqualNode<EntryContext>,
                                 EqualNode<EntryContext>,
                                 NotEqualNode<EntryContext>,
                                 LogicalAndNode<EntryContext>,
                                 LogicalOrNode<EntryContext>,
                                 LogicalXorNode<EntryContext>,
                                 LogicalNotNode<EntryContext>,
                                 ValueNode,
                                 EquityNode,
                                 EquityPercentNode,
                                 DrawdownNode,
                                 StrategyPerformanceNode,
                                 RequestedOrderPriceNode,
                                 RequestedOrderDirectionNode,
                                 IsPyramidingOrderNode,
                                 RawRequestedQuantityNode,
                                 RawRequestedQuantityLimitNode,
                                 DrawdownAdjustedQuantityNode,
                                 DrawdownAdjustedQuantityLimitNode,
                                 RequestedQuantityNode,
                                 RequestedNotionalNode,
                                 RequestedCostNode,
                                 EstimatedEntryFeeNode,
                                 EstimatedOneRExitFeeNode,
                                 RequestedOrderRiskDistanceNode,
                                 RequestedPriceRiskNode,
                                 RequestedRiskWithFeesNode,
                                 FrozenUnitQuantityNode>;

auto is_offset_comparison(std::string_view id) -> bool
{
  return id == "COMPARISON.ABOVE_BY" || id == "COMPARISON.ABOVE_BY_PERCENT" ||
         id == "COMPARISON.BELOW_BY" || id == "COMPARISON.BELOW_BY_PERCENT";
}

auto get_offset_comparison_node_id(const backtest::StrategyNode& node)
 -> std::string_view
{
  if(node_cast<AboveByNode<StrategyContext>>(node)) {
    return "COMPARISON.ABOVE_BY";
  }
  if(node_cast<AboveByPercentNode<StrategyContext>>(node)) {
    return "COMPARISON.ABOVE_BY_PERCENT";
  }
  if(node_cast<BelowByNode<StrategyContext>>(node)) {
    return "COMPARISON.BELOW_BY";
  }
  if(node_cast<BelowByPercentNode<StrategyContext>>(node)) {
    return "COMPARISON.BELOW_BY_PERCENT";
  }
  return {};
}

auto make_offset_comparison_node(std::string_view id,
                                 backtest::StrategyNode target,
                                 backtest::StrategyNode reference)
 -> backtest::StrategyNode
{
  if(id == "COMPARISON.ABOVE_BY") {
    return AboveByNode<StrategyContext>{
     std::move(target), std::move(reference), ValueNode{1.0}};
  }
  if(id == "COMPARISON.ABOVE_BY_PERCENT") {
    return AboveByPercentNode<StrategyContext>{
     std::move(target), std::move(reference), ValueNode{1.0}};
  }
  if(id == "COMPARISON.BELOW_BY") {
    return BelowByNode<StrategyContext>{
     std::move(target), std::move(reference), ValueNode{1.0}};
  }
  return BelowByPercentNode<StrategyContext>{
   std::move(target), std::move(reference), ValueNode{1.0}};
}

auto get_default_series_node(const std::string& series_id)
 -> ErasedNode<StrategyContext>
{
  for(const auto operation : backtest::price_tick_operations) {
    if(series_id == backtest::price_tick_node_id(operation)) {
      auto node = backtest::PriceTickNode{operation, CloseNode{}};
      if(operation == backtest::PriceTickOperation::Move)
        node.ticks = ValueNode{1.0};
      return node;
    }
  }
  if(series_id == "MARKET_DATA.OPEN") {
    return OpenNode{};
  } else if(series_id == "MARKET_DATA.CLOSE") {
    return CloseNode{};
  } else if(series_id == "MARKET_DATA.HIGH") {
    return HighNode{};
  } else if(series_id == "MARKET_DATA.LOW") {
    return LowNode{};
  } else if(series_id == "MARKET_DATA.PRICE_IN_RANGE") {
    return backtest::PriceInRangeNode{ValueNode{0.0}, ValueNode{0.0}};
  } else if(series_id == "MARKET_DATA.VOLUME") {
    return VolumeNode{};
  } else if(series_id == "OPERATOR.CHANGE") {
    return ChangeNode<StrategyContext>{CloseNode{}};
  } else if(series_id == "MARKET_DATA.FIELD") {
    return DataNode{};
  } else if(series_id == "EXTERN.FIELD") {
    return backtest::ExternFieldNode{"market", "CLOSE"};
  } else if(series_id == "PORTFOLIO.EQUITY") {
    return EquityNode{};
  } else if(series_id == "PORTFOLIO.EQUITY_PERCENT") {
    return EquityPercentNode{};
  } else if(series_id == "PORTFOLIO.DRAWDOWN") {
    return DrawdownNode{};
  } else if(series_id == "INDICATOR.SMA") {
    return SmaNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.EMA") {
    return EmaNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.WMA") {
    return WmaNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.HMA") {
    return HmaNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.RMA") {
    return RmaNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.RSI") {
    return RsiNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.ROC") {
    return RocNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.RVOL") {
    return RvolNode<StrategyContext>{14};
  } else if(series_id == "INDICATOR.HIGHEST") {
    return HighestNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.LOWEST") {
    return LowestNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.TR") {
    return TrNode<StrategyContext>{};
  } else if(series_id == "INDICATOR.MACD") {
    return MacdNode<StrategyContext>{CloseNode{}, 12, 26, 9};
  } else if(series_id == "INDICATOR.ATR") {
    return AtrNode<StrategyContext>{14};
  } else if(series_id == "INDICATOR.STDDEV") {
    return StddevNode<StrategyContext>{CloseNode{}, 14};
  } else if(series_id == "INDICATOR.BB") {
    return BbNode<StrategyContext>{CloseNode{}, 20, 2.0, MaNodeType::Sma};
  } else if(series_id == "INDICATOR.KC") {
    return KcNode<StrategyContext>{
     CloseNode{}, 20, 1.5, 14, KcBandNodeType::Atr, MaNodeType::Ema};
  } else if(series_id == "INDICATOR.DC") {
    return DonchianChannelNode<StrategyContext>{};
  } else if(series_id == "INDICATOR.STOCH") {
    return StochNode<StrategyContext>{14, 3, 3};
  } else if(series_id == "INDICATOR.STOCH_RSI") {
    return StochRsiNode<StrategyContext>{CloseNode{}, 14, 14, 3, 3};
  } else if(series_id == "SERIES.REFERENCE") {
    return SeriesNode{""};
  } else if(series_id == "VALUE.CONSTANT") {
    return ValueNode{0.0};
  } else if(series_id == "OPERATOR.LOOKBACK") {
    return LookbackNode<StrategyContext>{CloseNode{}, 1};
  } else if(series_id == "LOGIC.ALL_OF") {
    return AllOfNode<StrategyContext>{};
  } else if(series_id == "LOGIC.ANY_OF") {
    return AnyOfNode<StrategyContext>{};
  } else if(series_id == "LOGIC.NONE_OF") {
    return NoneOfNode<StrategyContext>{};
  } else if(series_id == "LOGIC.AT_LEAST_N_OF") {
    return AtLeastNOfNode<StrategyContext>{};
  } else if(series_id == "LOGIC.AT_MOST_N_OF") {
    return AtMostNOfNode<StrategyContext>{};
  } else if(series_id == "LOGIC.EXACTLY_N_OF") {
    return ExactlyNOfNode<StrategyContext>{};
  } else if(series_id == "LOGIC.ONE_OF") {
    return OneOfNode<StrategyContext>{};
  } else if(series_id == "LOGIC.ALWAYS") {
    return TrueNode{};
  } else if(series_id == "LOGIC.NEVER") {
    return FalseNode{};
  } else if(series_id == "COMPARISON.LESS_THAN") {
    return LessThanNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "COMPARISON.GREATER_THAN") {
    return GreaterThanNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "COMPARISON.LESS_EQUAL") {
    return LessEqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "COMPARISON.GREATER_EQUAL") {
    return GreaterEqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(is_offset_comparison(series_id)) {
    return make_offset_comparison_node(series_id, CloseNode{}, CloseNode{});
  } else if(series_id == "COMPARISON.EQUAL") {
    return EqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "COMPARISON.NOT_EQUAL") {
    return NotEqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "COMPARISON.CROSSOVER") {
    return CrossoverNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "COMPARISON.CROSSUNDER") {
    return CrossunderNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "LOGIC.NOT") {
    return LogicalNotNode<StrategyContext>{FalseNode{}};
  } else if(series_id == "LOGIC.AND") {
    return LogicalAndNode<StrategyContext>{FalseNode{}, FalseNode{}};
  } else if(series_id == "LOGIC.OR") {
    return LogicalOrNode<StrategyContext>{FalseNode{}, FalseNode{}};
  } else if(series_id == "LOGIC.XOR") {
    return LogicalXorNode<StrategyContext>{FalseNode{}, FalseNode{}};
  } else if(series_id == "CALL.MATCHES") {
    return backtest::CallMatchesNode{};
  } else if(series_id == "CALL.FIELD") {
    return backtest::CallNode{"", "field"};
  } else if(series_id == "INPUT.NUMERIC") {
    return NumericInputNode{"Input"};
  } else if(series_id == "OPERATOR.ADD") {
    return AddNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "OPERATOR.SUBTRACT") {
    return SubtractNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "OPERATOR.MULTIPLY") {
    return MultiplyNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "OPERATOR.DIVIDE") {
    return DivideNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "OPERATOR.NEGATE") {
    return NegateNode<StrategyContext>{CloseNode{}};
  } else if(series_id == "OPERATOR.SQRT") {
    return SqrtNode<StrategyContext>{CloseNode{}};
  } else if(series_id == "OPERATOR.PERCENTAGE") {
    return PercentageNode<StrategyContext>{CloseNode{}, 100.0};
  } else if(series_id == "RISK_DISTANCE.AMOUNT") {
    return RiskDistanceAmountNode<StrategyContext>{1000.0};
  } else if(series_id == "RISK_DISTANCE.PERCENT") {
    return RiskDistancePercentNode<StrategyContext>{1.0};
  } else if(series_id == "RISK_DISTANCE.ATR") {
    return RiskDistanceAtrNode<StrategyContext>{14.0, 2.0};
  } else if(series_id == "STOP_LOSS.AMOUNT") {
    return SlAmountNode<StrategyContext>{1000.0};
  } else if(series_id == "TAKE_PROFIT.AMOUNT") {
    return TpAmountNode<StrategyContext>{2000.0};
  } else if(series_id == "STOP_LOSS.PERCENT") {
    return SlPercentNode<StrategyContext>{10.0};
  } else if(series_id == "TAKE_PROFIT.PERCENT") {
    return TpPercentNode<StrategyContext>{20.0};
  } else if(series_id == "STOP_LOSS.ATR") {
    return SlAtrNode<StrategyContext>{14.0, 2.0};
  } else if(series_id == "TAKE_PROFIT.ATR") {
    return TpAtrNode<StrategyContext>{14.0, 4.0};
  } else if(series_id == "STOP_LOSS.ONE_R") {
    return Sl1RNode{};
  } else if(series_id == "STOP_LOSS.R_MULTIPLE") {
    return SlRMultipleNode<StrategyContext>{1.0};
  } else if(series_id == "TAKE_PROFIT.R_MULTIPLE") {
    return TpRMultipleNode<StrategyContext>{2.0};
  } else if(series_id == "POSITION.INITIAL_ENTRY_PRICE") {
    return InitialEntryPriceNode{};
  } else if(series_id == "POSITION.LATEST_ENTRY_PRICE") {
    return LatestEntryPriceNode{};
  } else if(series_id == "POSITION.AVERAGE_PRICE") {
    return AveragePriceNode{};
  } else if(series_id == "POSITION.STOP_TARGET_REF_PRICE") {
    return StopTargetRefPriceNode{};
  } else if(series_id == "POSITION.DIRECTION") {
    return PositionDirectionNode{};
  } else if(series_id == "POSITION.PYRAMIDING_LAYER") {
    return PyramidingLayerNode{};
  } else if(series_id == "POSITION.R_MULTIPLE") {
    return PositionRMultipleNode<StrategyContext>{};
  } else if(series_id == "OPERATOR.ABS_DIFF") {
    return AbsDiffNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(series_id == "OPERATOR.SELECT_OUTPUT") {
    return SelectOutputNode<StrategyContext>{CloseNode{},
                                             NodeOutput::MiddleBand};
  }

  throw std::invalid_argument{
   std::format("Unknown series node id: {}", series_id)};
}

auto get_default_portfolio_comparator_node(const std::string& id)
 -> ErasedNode<ComparatorContext>
{
  if(id == "VALUE.CONSTANT") {
    return ValueNode{0.0};
  } else if(id == "MARKET_DATA.OPEN") {
    return OpenNode{};
  } else if(id == "MARKET_DATA.HIGH") {
    return HighNode{};
  } else if(id == "MARKET_DATA.LOW") {
    return LowNode{};
  } else if(id == "MARKET_DATA.CLOSE") {
    return CloseNode{};
  } else if(id == "MARKET_DATA.VOLUME") {
    return VolumeNode{};
  } else if(id == "MARKET_DATA.FIELD") {
    return DataNode{};
  } else if(id == "STRATEGY_PERFORMANCE.VALUE") {
    return StrategyPerformanceNode{StrategyPerformanceMetric::LifetimeCount};
  } else if(id == "OPERATOR.LOOKBACK") {
    return LookbackNode<ComparatorContext>{CloseNode{}, 1};
  } else if(id == "REQUESTED_ORDER.PRICE") {
    return RequestedOrderPriceNode{};
  } else if(id == "REQUESTED_ORDER.DIRECTION") {
    return RequestedOrderDirectionNode{};
  } else if(id == "REQUESTED_ORDER.IS_PYRAMIDING") {
    return IsPyramidingOrderNode{};
  } else if(id == "REQUESTED_ORDER.RAW_QUANTITY") {
    return RawRequestedQuantityNode{};
  } else if(id == "REQUESTED_ORDER.RAW_QUANTITY_LIMIT") {
    return RawRequestedQuantityLimitNode{};
  } else if(id == "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY") {
    return DrawdownAdjustedQuantityNode{};
  } else if(id == "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY_LIMIT") {
    return DrawdownAdjustedQuantityLimitNode{};
  } else if(id == "REQUESTED_ORDER.QUANTITY") {
    return RequestedQuantityNode{};
  } else if(id == "REQUESTED_ORDER.NOTIONAL") {
    return RequestedNotionalNode{};
  } else if(id == "REQUESTED_ORDER.COST") {
    return RequestedCostNode{};
  } else if(id == "REQUESTED_ORDER.ESTIMATED_ENTRY_FEE") {
    return EstimatedEntryFeeNode{};
  } else if(id == "REQUESTED_ORDER.ESTIMATED_1R_EXIT_FEE") {
    return EstimatedOneRExitFeeNode{};
  } else if(id == "REQUESTED_ORDER.RISK_DISTANCE") {
    return RequestedOrderRiskDistanceNode{};
  } else if(id == "REQUESTED_ORDER.PRICE_RISK") {
    return RequestedPriceRiskNode{};
  } else if(id == "REQUESTED_ORDER.RISK_WITH_FEES") {
    return RequestedRiskWithFeesNode{};
  } else if(id == "REQUESTED_ORDER.FROZEN_UNIT_QUANTITY") {
    return FrozenUnitQuantityNode{};
  }

  const auto value = ErasedNode<ComparatorContext>{ValueNode{0.0}};
  const auto requested = ErasedNode<ComparatorContext>{RequestedQuantityNode{}};
  if(id == "OPERATOR.ADD") {
    return AddNode<ComparatorContext>{requested, value};
  } else if(id == "OPERATOR.SUBTRACT") {
    return SubtractNode<ComparatorContext>{requested, value};
  } else if(id == "OPERATOR.MULTIPLY") {
    return MultiplyNode<ComparatorContext>{requested, ValueNode{1.0}};
  } else if(id == "OPERATOR.DIVIDE") {
    return DivideNode<ComparatorContext>{requested, ValueNode{1.0}};
  } else if(id == "OPERATOR.ABS_DIFF") {
    return AbsDiffNode<ComparatorContext>{requested, value};
  } else if(id == "OPERATOR.MAX") {
    return MaxNode<ComparatorContext>{requested, value};
  } else if(id == "OPERATOR.MIN") {
    return MinNode<ComparatorContext>{requested, value};
  } else if(id == "OPERATOR.NEGATE") {
    return NegateNode<ComparatorContext>{requested};
  } else if(id == "OPERATOR.ABS") {
    return AbsNode<ComparatorContext>{requested};
  } else if(id == "OPERATOR.SQRT") {
    return SqrtNode<ComparatorContext>{requested};
  } else if(id == "OPERATOR.POSITIVE_PART") {
    return PositivePartNode<ComparatorContext>{requested};
  } else if(id == "OPERATOR.NEGATIVE_PART") {
    return NegativePartNode<ComparatorContext>{requested};
  }
  throw std::invalid_argument{
   std::format("Unknown requested order node id: {}", id)};
}

auto get_portfolio_comparator_node_id(const backtest::ComparatorNode& node)
 -> std::string
{
  auto parser = backtest::make_requested_order_comparator_config_parser();
  return backtest::config_string(parser.serialize_node(node).at("method"));
}

auto get_series_node_id(const ErasedNode<StrategyContext>& node) -> std::string
{
  if(node_cast<SelectOutputNode<StrategyContext>>(node)) {
    return "OPERATOR.SELECT_OUTPUT";
  } else if(node_cast<SeriesNode>(node)) {
    return "SERIES.REFERENCE";
  } else if(node_cast<CloseNode>(node)) {
    return "MARKET_DATA.CLOSE";
  } else if(node_cast<OpenNode>(node)) {
    return "MARKET_DATA.OPEN";
  } else if(node_cast<HighNode>(node)) {
    return "MARKET_DATA.HIGH";
  } else if(node_cast<LowNode>(node)) {
    return "MARKET_DATA.LOW";
  } else if(node_cast<VolumeNode>(node)) {
    return "MARKET_DATA.VOLUME";
  } else if(node_cast<ChangeNode<StrategyContext>>(node)) {
    return "OPERATOR.CHANGE";
  } else if(node_cast<RequestedOrderPriceNode>(node)) {
    return "REQUESTED_ORDER.PRICE";
  } else if(node_cast<RequestedOrderDirectionNode>(node)) {
    return "REQUESTED_ORDER.DIRECTION";
  } else if(node_cast<IsPyramidingOrderNode>(node)) {
    return "REQUESTED_ORDER.IS_PYRAMIDING";
  } else if(node_cast<RawRequestedQuantityNode>(node)) {
    return "REQUESTED_ORDER.RAW_QUANTITY";
  } else if(node_cast<RawRequestedQuantityLimitNode>(node)) {
    return "REQUESTED_ORDER.RAW_QUANTITY_LIMIT";
  } else if(node_cast<DrawdownAdjustedQuantityNode>(node)) {
    return "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY";
  } else if(node_cast<DrawdownAdjustedQuantityLimitNode>(node)) {
    return "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY_LIMIT";
  } else if(node_cast<RequestedQuantityNode>(node)) {
    return "REQUESTED_ORDER.QUANTITY";
  } else if(node_cast<RequestedNotionalNode>(node)) {
    return "REQUESTED_ORDER.NOTIONAL";
  } else if(node_cast<RequestedCostNode>(node)) {
    return "REQUESTED_ORDER.COST";
  } else if(node_cast<EstimatedEntryFeeNode>(node)) {
    return "REQUESTED_ORDER.ESTIMATED_ENTRY_FEE";
  } else if(node_cast<EstimatedOneRExitFeeNode>(node)) {
    return "REQUESTED_ORDER.ESTIMATED_1R_EXIT_FEE";
  } else if(node_cast<RequestedOrderRiskDistanceNode>(node)) {
    return "REQUESTED_ORDER.RISK_DISTANCE";
  } else if(node_cast<RequestedPriceRiskNode>(node)) {
    return "REQUESTED_ORDER.PRICE_RISK";
  } else if(node_cast<RequestedRiskWithFeesNode>(node)) {
    return "REQUESTED_ORDER.RISK_WITH_FEES";
  } else if(node_cast<FrozenUnitQuantityNode>(node)) {
    return "REQUESTED_ORDER.FROZEN_UNIT_QUANTITY";
  } else if(node_cast<DataNode>(node)) {
    return "MARKET_DATA.FIELD";
  } else if(node_cast<backtest::ExternFieldNode>(node)) {
    return "EXTERN.FIELD";
  } else if(const auto* tick = node_cast<backtest::PriceTickNode>(node)) {
    return backtest::price_tick_node_id(tick->operation);
  } else if(node_cast<backtest::PriceInRangeNode>(node)) {
    return "MARKET_DATA.PRICE_IN_RANGE";
  } else if(node_cast<EquityNode>(node)) {
    return "PORTFOLIO.EQUITY";
  } else if(node_cast<EquityPercentNode>(node)) {
    return "PORTFOLIO.EQUITY_PERCENT";
  } else if(node_cast<DrawdownNode>(node)) {
    return "PORTFOLIO.DRAWDOWN";
  } else if(node_cast<ValueNode>(node)) {
    return "VALUE.CONSTANT";
  } else if(node_cast<StddevNode<StrategyContext>>(node)) {
    return "INDICATOR.STDDEV";
  } else if(node_cast<BbNode<StrategyContext>>(node)) {
    return "INDICATOR.BB";
  } else if(node_cast<KcNode<StrategyContext>>(node)) {
    return "INDICATOR.KC";
  } else if(node_cast<DonchianChannelNode<StrategyContext>>(node)) {
    return "INDICATOR.DC";
  } else if(node_cast<SmaNode<StrategyContext>>(node)) {
    return "INDICATOR.SMA";
  } else if(node_cast<EmaNode<StrategyContext>>(node)) {
    return "INDICATOR.EMA";
  } else if(node_cast<WmaNode<StrategyContext>>(node)) {
    return "INDICATOR.WMA";
  } else if(node_cast<HmaNode<StrategyContext>>(node)) {
    return "INDICATOR.HMA";
  } else if(node_cast<RmaNode<StrategyContext>>(node)) {
    return "INDICATOR.RMA";
  } else if(node_cast<RsiNode<StrategyContext>>(node)) {
    return "INDICATOR.RSI";
  } else if(node_cast<RocNode<StrategyContext>>(node)) {
    return "INDICATOR.ROC";
  } else if(node_cast<RvolNode<StrategyContext>>(node)) {
    return "INDICATOR.RVOL";
  } else if(node_cast<HighestNode<StrategyContext>>(node)) {
    return "INDICATOR.HIGHEST";
  } else if(node_cast<LowestNode<StrategyContext>>(node)) {
    return "INDICATOR.LOWEST";
  } else if(node_cast<TrNode<StrategyContext>>(node)) {
    return "INDICATOR.TR";
  } else if(node_cast<MacdNode<StrategyContext>>(node)) {
    return "INDICATOR.MACD";
  } else if(node_cast<AtrNode<StrategyContext>>(node)) {
    return "INDICATOR.ATR";
  } else if(node_cast<StochNode<StrategyContext>>(node)) {
    return "INDICATOR.STOCH";
  } else if(node_cast<StochRsiNode<StrategyContext>>(node)) {
    return "INDICATOR.STOCH_RSI";
  } else if(node_cast<AddNode<StrategyContext>>(node)) {
    return "OPERATOR.ADD";
  } else if(node_cast<SubtractNode<StrategyContext>>(node)) {
    return "OPERATOR.SUBTRACT";
  } else if(node_cast<MultiplyNode<StrategyContext>>(node)) {
    return "OPERATOR.MULTIPLY";
  } else if(node_cast<DivideNode<StrategyContext>>(node)) {
    return "OPERATOR.DIVIDE";
  } else if(node_cast<NegateNode<StrategyContext>>(node)) {
    return "OPERATOR.NEGATE";
  } else if(node_cast<SqrtNode<StrategyContext>>(node)) {
    return "OPERATOR.SQRT";
  } else if(node_cast<PercentageNode<StrategyContext>>(node)) {
    return "OPERATOR.PERCENTAGE";
  } else if(node_cast<RiskDistanceAmountNode<StrategyContext>>(node)) {
    return "RISK_DISTANCE.AMOUNT";
  } else if(node_cast<RiskDistancePercentNode<StrategyContext>>(node)) {
    return "RISK_DISTANCE.PERCENT";
  } else if(node_cast<RiskDistanceAtrNode<StrategyContext>>(node)) {
    return "RISK_DISTANCE.ATR";
  } else if(node_cast<SlAmountNode<StrategyContext>>(node)) {
    return "STOP_LOSS.AMOUNT";
  } else if(node_cast<TpAmountNode<StrategyContext>>(node)) {
    return "TAKE_PROFIT.AMOUNT";
  } else if(node_cast<SlPercentNode<StrategyContext>>(node)) {
    return "STOP_LOSS.PERCENT";
  } else if(node_cast<TpPercentNode<StrategyContext>>(node)) {
    return "TAKE_PROFIT.PERCENT";
  } else if(node_cast<SlAtrNode<StrategyContext>>(node)) {
    return "STOP_LOSS.ATR";
  } else if(node_cast<TpAtrNode<StrategyContext>>(node)) {
    return "TAKE_PROFIT.ATR";
  } else if(node_cast<Sl1RNode>(node)) {
    return "STOP_LOSS.ONE_R";
  } else if(node_cast<SlRMultipleNode<StrategyContext>>(node)) {
    return "STOP_LOSS.R_MULTIPLE";
  } else if(node_cast<TpRMultipleNode<StrategyContext>>(node)) {
    return "TAKE_PROFIT.R_MULTIPLE";
  } else if(node_cast<InitialEntryPriceNode>(node)) {
    return "POSITION.INITIAL_ENTRY_PRICE";
  } else if(node_cast<LatestEntryPriceNode>(node)) {
    return "POSITION.LATEST_ENTRY_PRICE";
  } else if(node_cast<AveragePriceNode>(node)) {
    return "POSITION.AVERAGE_PRICE";
  } else if(node_cast<StopTargetRefPriceNode>(node)) {
    return "POSITION.STOP_TARGET_REF_PRICE";
  } else if(node_cast<PositionDirectionNode>(node)) {
    return "POSITION.DIRECTION";
  } else if(node_cast<PyramidingLayerNode>(node)) {
    return "POSITION.PYRAMIDING_LAYER";
  } else if(node_cast<PositionRMultipleNode<StrategyContext>>(node)) {
    return "POSITION.R_MULTIPLE";
  } else if(node_cast<AbsDiffNode<StrategyContext>>(node)) {
    return "OPERATOR.ABS_DIFF";
  } else if(node_cast<AbsNode<StrategyContext>>(node)) {
    return "OPERATOR.ABS";
  } else if(node_cast<MaxNode<StrategyContext>>(node)) {
    return "OPERATOR.MAX";
  } else if(node_cast<MinNode<StrategyContext>>(node)) {
    return "OPERATOR.MIN";
  } else if(node_cast<PositivePartNode<StrategyContext>>(node)) {
    return "OPERATOR.POSITIVE_PART";
  } else if(node_cast<NegativePartNode<StrategyContext>>(node)) {
    return "OPERATOR.NEGATIVE_PART";
  } else if(node_cast<LookbackNode<StrategyContext>>(node)) {
    return "OPERATOR.LOOKBACK";
  } else if(node_cast<backtest::CallMatchesNode>(node)) {
    return "CALL.MATCHES";
  } else if(node_cast<backtest::CallNode>(node)) {
    return "CALL.FIELD";
  } else if(node_cast<NumericInputNode>(node)) {
    return "INPUT.NUMERIC";
  } else if(node_cast<AllOfNode<StrategyContext>>(node)) {
    return "LOGIC.ALL_OF";
  } else if(node_cast<AnyOfNode<StrategyContext>>(node)) {
    return "LOGIC.ANY_OF";
  } else if(node_cast<NoneOfNode<StrategyContext>>(node)) {
    return "LOGIC.NONE_OF";
  } else if(node_cast<AtLeastNOfNode<StrategyContext>>(node)) {
    return "LOGIC.AT_LEAST_N_OF";
  } else if(node_cast<AtMostNOfNode<StrategyContext>>(node)) {
    return "LOGIC.AT_MOST_N_OF";
  } else if(node_cast<ExactlyNOfNode<StrategyContext>>(node)) {
    return "LOGIC.EXACTLY_N_OF";
  } else if(node_cast<OneOfNode<StrategyContext>>(node)) {
    return "LOGIC.ONE_OF";
  } else if(node_cast<TrueNode>(node)) {
    return "LOGIC.ALWAYS";
  } else if(node_cast<FalseNode>(node)) {
    return "LOGIC.NEVER";
  } else if(node_cast<LessThanNode<StrategyContext>>(node)) {
    return "COMPARISON.LESS_THAN";
  } else if(node_cast<GreaterThanNode<StrategyContext>>(node)) {
    return "COMPARISON.GREATER_THAN";
  } else if(node_cast<LessEqualNode<StrategyContext>>(node)) {
    return "COMPARISON.LESS_EQUAL";
  } else if(node_cast<GreaterEqualNode<StrategyContext>>(node)) {
    return "COMPARISON.GREATER_EQUAL";
  } else if(const auto id = get_offset_comparison_node_id(node); !id.empty()) {
    return std::string{id};
  } else if(node_cast<EqualNode<StrategyContext>>(node)) {
    return "COMPARISON.EQUAL";
  } else if(node_cast<NotEqualNode<StrategyContext>>(node)) {
    return "COMPARISON.NOT_EQUAL";
  } else if(node_cast<CrossoverNode<StrategyContext>>(node)) {
    return "COMPARISON.CROSSOVER";
  } else if(node_cast<CrossunderNode<StrategyContext>>(node)) {
    return "COMPARISON.CROSSUNDER";
  } else if(node_cast<LogicalNotNode<StrategyContext>>(node)) {
    return "LOGIC.NOT";
  } else if(node_cast<LogicalAndNode<StrategyContext>>(node)) {
    return "LOGIC.AND";
  } else if(node_cast<LogicalOrNode<StrategyContext>>(node)) {
    return "LOGIC.OR";
  } else if(node_cast<LogicalXorNode<StrategyContext>>(node)) {
    return "LOGIC.XOR";
  }

  return "UNKNOWN";
}

auto get_series_node_title(const std::string& series_id) -> std::string
{
  for(const auto operation : backtest::price_tick_operations) {
    if(series_id == backtest::price_tick_node_id(operation))
      return backtest::price_tick_node_title(operation);
  }
  if(series_id == "REQUESTED_ORDER.PRICE") {
    return "Requested Order Price";
  } else if(series_id == "REQUESTED_ORDER.DIRECTION") {
    return "Requested Order Direction";
  } else if(series_id == "REQUESTED_ORDER.IS_PYRAMIDING") {
    return "Is Pyramiding Order";
  } else if(series_id == "REQUESTED_ORDER.RAW_QUANTITY") {
    return "Raw Requested Quantity";
  } else if(series_id == "REQUESTED_ORDER.RAW_QUANTITY_LIMIT") {
    return "Raw Requested Quantity Limit";
  } else if(series_id == "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY") {
    return "Drawdown-Adjusted Quantity";
  } else if(series_id == "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY_LIMIT") {
    return "Drawdown-Adjusted Quantity Limit";
  } else if(series_id == "REQUESTED_ORDER.QUANTITY") {
    return "Requested Quantity";
  } else if(series_id == "REQUESTED_ORDER.NOTIONAL") {
    return "Requested Notional";
  } else if(series_id == "REQUESTED_ORDER.COST") {
    return "Requested Cost";
  } else if(series_id == "REQUESTED_ORDER.ESTIMATED_ENTRY_FEE") {
    return "Estimated Entry Fee";
  } else if(series_id == "REQUESTED_ORDER.ESTIMATED_1R_EXIT_FEE") {
    return "Estimated 1R Exit Fee";
  } else if(series_id == "REQUESTED_ORDER.RISK_DISTANCE") {
    return "Risk Distance";
  } else if(series_id == "REQUESTED_ORDER.PRICE_RISK") {
    return "Requested Price Risk";
  } else if(series_id == "REQUESTED_ORDER.RISK_WITH_FEES") {
    return "Requested Risk With Fees";
  } else if(series_id == "REQUESTED_ORDER.FROZEN_UNIT_QUANTITY") {
    return "Frozen Unit Quantity";
  } else if(series_id == "STRATEGY_PERFORMANCE.VALUE") {
    return "Strategy Performance";
  } else if(series_id == "OPERATOR.ABS") {
    return "Absolute Value";
  } else if(series_id == "OPERATOR.MAX") {
    return "Maximum";
  } else if(series_id == "OPERATOR.MIN") {
    return "Minimum";
  } else if(series_id == "OPERATOR.POSITIVE_PART") {
    return "Positive Part";
  } else if(series_id == "OPERATOR.NEGATIVE_PART") {
    return "Negative Part";
  } else if(series_id == "MARKET_DATA.OPEN") {
    return "Open Price";
  } else if(series_id == "MARKET_DATA.CLOSE") {
    return "Close Price";
  } else if(series_id == "MARKET_DATA.HIGH") {
    return "High Price";
  } else if(series_id == "MARKET_DATA.LOW") {
    return "Low Price";
  } else if(series_id == "MARKET_DATA.PRICE_IN_RANGE") {
    return "Price In Range";
  } else if(series_id == "MARKET_DATA.VOLUME") {
    return "Volume";
  } else if(series_id == "OPERATOR.CHANGE") {
    return "Change";
  } else if(series_id == "MARKET_DATA.FIELD") {
    return "Data";
  } else if(series_id == "PORTFOLIO.EQUITY") {
    return "Equity";
  } else if(series_id == "PORTFOLIO.EQUITY_PERCENT") {
    return "Equity (%)";
  } else if(series_id == "PORTFOLIO.DRAWDOWN") {
    return "Drawdown";
  } else if(series_id == "INDICATOR.SMA") {
    return "Simple Moving Average (SMA)";
  } else if(series_id == "INDICATOR.EMA") {
    return "Exponential Moving Average (EMA)";
  } else if(series_id == "INDICATOR.WMA") {
    return "Weighted Moving Average (WMA)";
  } else if(series_id == "INDICATOR.HMA") {
    return "Hull Moving Average (HMA)";
  } else if(series_id == "INDICATOR.RMA") {
    return "Running Moving Average (RMA)";
  } else if(series_id == "INDICATOR.RSI") {
    return "Relative Strength Index (RSI)";
  } else if(series_id == "INDICATOR.ROC") {
    return "Rate of Change (ROC)";
  } else if(series_id == "INDICATOR.RVOL") {
    return "Relative Volume (RVOL)";
  } else if(series_id == "INDICATOR.HIGHEST") {
    return "Highest";
  } else if(series_id == "INDICATOR.LOWEST") {
    return "Lowest";
  } else if(series_id == "INDICATOR.TR") {
    return "True Range (TR)";
  } else if(series_id == "INDICATOR.MACD") {
    return "Moving Average Convergence Divergence (MACD)";
  } else if(series_id == "INDICATOR.ATR") {
    return "Average True Range (ATR)";
  } else if(series_id == "INDICATOR.STDDEV") {
    return "Standard Deviation (STDDEV)";
  } else if(series_id == "INDICATOR.BB") {
    return "Bollinger Bands";
  } else if(series_id == "INDICATOR.KC") {
    return "Keltner Channel (KC)";
  } else if(series_id == "INDICATOR.DC") {
    return "Donchian Channels (DC)";
  } else if(series_id == "INDICATOR.STOCH") {
    return "Stochastic Oscillator";
  } else if(series_id == "INDICATOR.STOCH_RSI") {
    return "Stochastic RSI";
  } else if(series_id == "SERIES.REFERENCE") {
    return "Series";
  } else if(series_id == "VALUE.CONSTANT") {
    return "Value";
  } else if(series_id == "OPERATOR.LOOKBACK") {
    return "Lookback";
  } else if(series_id == "LOGIC.ALL_OF") {
    return "All Of";
  } else if(series_id == "LOGIC.ANY_OF") {
    return "Any Of";
  } else if(series_id == "LOGIC.NONE_OF") {
    return "None Of";
  } else if(series_id == "LOGIC.AT_LEAST_N_OF") {
    return "At Least N Of";
  } else if(series_id == "LOGIC.AT_MOST_N_OF") {
    return "At Most N Of";
  } else if(series_id == "LOGIC.EXACTLY_N_OF") {
    return "Exactly N Of";
  } else if(series_id == "LOGIC.ONE_OF") {
    return "One Of";
  } else if(series_id == "LOGIC.ALWAYS") {
    return "Always";
  } else if(series_id == "LOGIC.NEVER") {
    return "Never";
  } else if(series_id == "COMPARISON.LESS_THAN") {
    return "Less Than";
  } else if(series_id == "COMPARISON.GREATER_THAN") {
    return "Greater Than";
  } else if(series_id == "COMPARISON.LESS_EQUAL") {
    return "Less Equal";
  } else if(series_id == "COMPARISON.GREATER_EQUAL") {
    return "Greater Equal";
  } else if(series_id == "COMPARISON.ABOVE_BY") {
    return "Above By";
  } else if(series_id == "COMPARISON.ABOVE_BY_PERCENT") {
    return "Above By Percent";
  } else if(series_id == "COMPARISON.BELOW_BY") {
    return "Below By";
  } else if(series_id == "COMPARISON.BELOW_BY_PERCENT") {
    return "Below By Percent";
  } else if(series_id == "COMPARISON.EQUAL") {
    return "Equal";
  } else if(series_id == "COMPARISON.NOT_EQUAL") {
    return "Not Equal";
  } else if(series_id == "COMPARISON.CROSSOVER") {
    return "Crossover";
  } else if(series_id == "COMPARISON.CROSSUNDER") {
    return "Crossunder";
  } else if(series_id == "LOGIC.NOT") {
    return "Not";
  } else if(series_id == "LOGIC.AND") {
    return "And";
  } else if(series_id == "LOGIC.OR") {
    return "Or";
  } else if(series_id == "LOGIC.XOR") {
    return "Xor";
  } else if(series_id == "INPUT.NUMERIC") {
    return "From Input";
  } else if(series_id == "EXTERN.FIELD") {
    return "External Field";
  } else if(series_id == "CALL.MATCHES") {
    return "Call Matches";
  } else if(series_id == "CALL.FIELD") {
    return "Call Field";
  } else if(series_id == "OPERATOR.ADD") {
    return "Addition";
  } else if(series_id == "OPERATOR.SUBTRACT") {
    return "Subtraction";
  } else if(series_id == "OPERATOR.MULTIPLY") {
    return "Multiplication";
  } else if(series_id == "OPERATOR.DIVIDE") {
    return "Division";
  } else if(series_id == "OPERATOR.NEGATE") {
    return "Negation";
  } else if(series_id == "OPERATOR.SQRT") {
    return "Square Root";
  } else if(series_id == "OPERATOR.PERCENTAGE") {
    return "Percentage";
  } else if(series_id == "RISK_DISTANCE.AMOUNT") {
    return "1R Amount Distance";
  } else if(series_id == "RISK_DISTANCE.PERCENT") {
    return "1R Percentage Distance";
  } else if(series_id == "RISK_DISTANCE.ATR") {
    return "1R ATR Distance";
  } else if(series_id == "STOP_LOSS.AMOUNT") {
    return "Stop Loss Amount";
  } else if(series_id == "TAKE_PROFIT.AMOUNT") {
    return "Take Profit Amount";
  } else if(series_id == "STOP_LOSS.PERCENT") {
    return "Stop Loss Percent";
  } else if(series_id == "TAKE_PROFIT.PERCENT") {
    return "Take Profit Percent";
  } else if(series_id == "STOP_LOSS.ATR") {
    return "Stop Loss ATR";
  } else if(series_id == "TAKE_PROFIT.ATR") {
    return "Take Profit ATR";
  } else if(series_id == "STOP_LOSS.ONE_R") {
    return "Stop Loss 1R";
  } else if(series_id == "STOP_LOSS.R_MULTIPLE") {
    return "Stop Loss R-Multiple";
  } else if(series_id == "TAKE_PROFIT.R_MULTIPLE") {
    return "Take Profit R-Multiple";
  } else if(series_id == "POSITION.INITIAL_ENTRY_PRICE") {
    return "Initial Entry Price";
  } else if(series_id == "POSITION.LATEST_ENTRY_PRICE") {
    return "Latest Entry Price";
  } else if(series_id == "POSITION.AVERAGE_PRICE") {
    return "Average Price";
  } else if(series_id == "POSITION.STOP_TARGET_REF_PRICE") {
    return "Stop/Target Reference Price";
  } else if(series_id == "POSITION.DIRECTION") {
    return "Position Direction";
  } else if(series_id == "POSITION.PYRAMIDING_LAYER") {
    return "Pyramiding Layer";
  } else if(series_id == "POSITION.R_MULTIPLE") {
    return "Position R-Multiple";
  } else if(series_id == "OPERATOR.ABS_DIFF") {
    return "Absolute Difference";
  } else if(series_id == "OPERATOR.SELECT_OUTPUT") {
    return "Select Output";
  }

  return "Unknown";
}

auto get_portfolio_comparator_node_combo_entries()
 -> const std::vector<ui::ComboEntry>&
{
  static const auto entries = [] {
    const auto ids = std::vector<std::string>{
     "REQUESTED_ORDER.PRICE",
     "REQUESTED_ORDER.DIRECTION",
     "REQUESTED_ORDER.IS_PYRAMIDING",
     "REQUESTED_ORDER.RAW_QUANTITY",
     "REQUESTED_ORDER.RAW_QUANTITY_LIMIT",
     "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY",
     "REQUESTED_ORDER.DRAWDOWN_ADJUSTED_QUANTITY_LIMIT",
     "REQUESTED_ORDER.QUANTITY",
     "REQUESTED_ORDER.NOTIONAL",
     "REQUESTED_ORDER.COST",
     "REQUESTED_ORDER.ESTIMATED_ENTRY_FEE",
     "REQUESTED_ORDER.ESTIMATED_1R_EXIT_FEE",
     "REQUESTED_ORDER.RISK_DISTANCE",
     "REQUESTED_ORDER.PRICE_RISK",
     "REQUESTED_ORDER.RISK_WITH_FEES",
     "REQUESTED_ORDER.FROZEN_UNIT_QUANTITY",
     "STRATEGY_PERFORMANCE.VALUE",
     "MARKET_DATA.OPEN",
     "MARKET_DATA.HIGH",
     "MARKET_DATA.LOW",
     "MARKET_DATA.CLOSE",
     "MARKET_DATA.VOLUME",
     "MARKET_DATA.FIELD",
     "OPERATOR.LOOKBACK",
     "VALUE.CONSTANT",
     "OPERATOR.ADD",
     "OPERATOR.SUBTRACT",
     "OPERATOR.MULTIPLY",
     "OPERATOR.DIVIDE",
     "OPERATOR.NEGATE",
     "OPERATOR.ABS",
     "OPERATOR.ABS_DIFF",
     "OPERATOR.SQRT",
     "OPERATOR.MAX",
     "OPERATOR.MIN",
     "OPERATOR.POSITIVE_PART",
     "OPERATOR.NEGATIVE_PART"};
    auto result = std::vector<ui::ComboEntry>{};
    result.reserve(ids.size());
    for(const auto& id : ids) {
      const auto category =
       id == "STRATEGY_PERFORMANCE.VALUE" ? "Strategy Performance"
       : id == "MARKET_DATA.OPEN" || id == "MARKET_DATA.HIGH" ||
          id == "MARKET_DATA.LOW" || id == "MARKET_DATA.CLOSE" ||
          id == "MARKET_DATA.VOLUME" || id == "MARKET_DATA.FIELD" ||
          id == "OPERATOR.LOOKBACK"
         ? "Asset Data"
        : id == "VALUE.CONSTANT" || id == "OPERATOR.ADD" ||
           id == "OPERATOR.SUBTRACT" || id == "OPERATOR.MULTIPLY" ||
           id == "OPERATOR.DIVIDE" || id == "OPERATOR.NEGATE" ||
           id == "OPERATOR.ABS" || id == "OPERATOR.ABS_DIFF" ||
           id == "OPERATOR.SQRT" || id == "OPERATOR.MAX" ||
           id == "OPERATOR.MIN" || id == "OPERATOR.POSITIVE_PART" ||
           id == "OPERATOR.NEGATIVE_PART"
          ? "Math"
          : "Requested Order";
      result.push_back(ui::ComboEntry{
       .id = id, .title = get_series_node_title(id), .category = category});
    }
    return result;
  }();
  return entries;
}

// Category taxonomy used to group the series node picker so the ~68 node
// types are browsable instead of one long flat list.
auto get_series_node_category(const std::string& series_id) -> std::string
{
  static const auto category_by_id =
   std::unordered_map<std::string, std::string>{
    {"MARKET_DATA.OPEN", "Price & Volume"},
    {"MARKET_DATA.PRICE_IN_RANGE", "Price & Volume"},
    {"MARKET_DATA.CLOSE", "Price & Volume"},
    {"MARKET_DATA.HIGH", "Price & Volume"},
    {"MARKET_DATA.LOW", "Price & Volume"},
    {"MARKET_DATA.VOLUME", "Price & Volume"},
    {"EXTERN.FIELD", "Price & Volume"},
    {"OPERATOR.CHANGE", "Price & Volume"},
    {"INDICATOR.HIGHEST", "Price & Volume"},
    {"INDICATOR.LOWEST", "Price & Volume"},
    {"MARKET_DATA.FIELD", "Account & Equity"},
    {"PORTFOLIO.EQUITY", "Account & Equity"},
    {"PORTFOLIO.EQUITY_PERCENT", "Account & Equity"},
    {"PORTFOLIO.DRAWDOWN", "Account & Equity"},
    {"INDICATOR.SMA", "Trend & Moving Averages"},
    {"INDICATOR.EMA", "Trend & Moving Averages"},
    {"INDICATOR.WMA", "Trend & Moving Averages"},
    {"INDICATOR.HMA", "Trend & Moving Averages"},
    {"INDICATOR.RMA", "Trend & Moving Averages"},
    {"INDICATOR.RSI", "Momentum & Oscillators"},
    {"INDICATOR.ROC", "Momentum & Oscillators"},
    {"INDICATOR.RVOL", "Momentum & Oscillators"},
    {"INDICATOR.STOCH", "Momentum & Oscillators"},
    {"INDICATOR.STOCH_RSI", "Momentum & Oscillators"},
    {"INDICATOR.MACD", "Momentum & Oscillators"},
    {"INDICATOR.TR", "Volatility & Bands"},
    {"INDICATOR.ATR", "Volatility & Bands"},
    {"INDICATOR.STDDEV", "Volatility & Bands"},
    {"INDICATOR.BB", "Volatility & Bands"},
    {"INDICATOR.KC", "Volatility & Bands"},
    {"INDICATOR.DC", "Volatility & Bands"},
    {"OPERATOR.ADD", "Math & Arithmetic"},
    {"OPERATOR.SUBTRACT", "Math & Arithmetic"},
    {"OPERATOR.MULTIPLY", "Math & Arithmetic"},
    {"OPERATOR.DIVIDE", "Math & Arithmetic"},
    {"OPERATOR.NEGATE", "Math & Arithmetic"},
    {"OPERATOR.SQRT", "Math & Arithmetic"},
    {"OPERATOR.PERCENTAGE", "Math & Arithmetic"},
    {"OPERATOR.ABS_DIFF", "Math & Arithmetic"},
    {"STOP_LOSS.AMOUNT", "Position & Risk"},
    {"TAKE_PROFIT.AMOUNT", "Position & Risk"},
    {"STOP_LOSS.PERCENT", "Position & Risk"},
    {"TAKE_PROFIT.PERCENT", "Position & Risk"},
    {"STOP_LOSS.ATR", "Position & Risk"},
    {"TAKE_PROFIT.ATR", "Position & Risk"},
    {"STOP_LOSS.ONE_R", "Position & Risk"},
    {"STOP_LOSS.R_MULTIPLE", "Position & Risk"},
    {"TAKE_PROFIT.R_MULTIPLE", "Position & Risk"},
    {"POSITION.INITIAL_ENTRY_PRICE", "Position & Risk"},
    {"POSITION.LATEST_ENTRY_PRICE", "Position & Risk"},
    {"POSITION.AVERAGE_PRICE", "Position & Risk"},
    {"POSITION.STOP_TARGET_REF_PRICE", "Position & Risk"},
    {"POSITION.DIRECTION", "Position & Risk"},
    {"POSITION.PYRAMIDING_LAYER", "Position & Risk"},
    {"POSITION.R_MULTIPLE", "Position & Risk"},
    {"LOGIC.ALL_OF", "Logic & Comparison"},
    {"LOGIC.ANY_OF", "Logic & Comparison"},
    {"LOGIC.NONE_OF", "Logic & Comparison"},
    {"LOGIC.AT_LEAST_N_OF", "Logic & Comparison"},
    {"LOGIC.AT_MOST_N_OF", "Logic & Comparison"},
    {"LOGIC.EXACTLY_N_OF", "Logic & Comparison"},
    {"LOGIC.ONE_OF", "Logic & Comparison"},
    {"LOGIC.ALWAYS", "Logic & Comparison"},
    {"LOGIC.NEVER", "Logic & Comparison"},
    {"COMPARISON.LESS_THAN", "Logic & Comparison"},
    {"COMPARISON.GREATER_THAN", "Logic & Comparison"},
    {"COMPARISON.LESS_EQUAL", "Logic & Comparison"},
    {"COMPARISON.GREATER_EQUAL", "Logic & Comparison"},
    {"COMPARISON.ABOVE_BY", "Logic & Comparison"},
    {"COMPARISON.ABOVE_BY_PERCENT", "Logic & Comparison"},
    {"COMPARISON.BELOW_BY", "Logic & Comparison"},
    {"COMPARISON.BELOW_BY_PERCENT", "Logic & Comparison"},
    {"COMPARISON.EQUAL", "Logic & Comparison"},
    {"COMPARISON.NOT_EQUAL", "Logic & Comparison"},
    {"COMPARISON.CROSSOVER", "Logic & Comparison"},
    {"COMPARISON.CROSSUNDER", "Logic & Comparison"},
    {"LOGIC.NOT", "Logic & Comparison"},
    {"LOGIC.AND", "Logic & Comparison"},
    {"LOGIC.OR", "Logic & Comparison"},
    {"LOGIC.XOR", "Logic & Comparison"},
    {"OPERATOR.SELECT_OUTPUT", "Custom & Input"},
    {"SERIES.REFERENCE", "Custom & Input"},
    {"VALUE.CONSTANT", "Custom & Input"},
    {"OPERATOR.LOOKBACK", "Custom & Input"},
    {"INPUT.NUMERIC", "Custom & Input"},
    {"CALL.MATCHES", "Custom & Input"},
    {"CALL.FIELD", "Custom & Input"},
   };

  const auto it = category_by_id.find(series_id);
  return it != category_by_id.end() ? it->second : "Other";
}

// Series node ids ordered by category so they render as grouped sections in
// the searchable combo (categories must be adjacent for grouping to work).
auto get_series_node_combo_entries() -> const std::vector<ui::ComboEntry>&
{
  static const auto entries = [] {
    static const auto ordered_ids = std::vector<std::string>{
     "MARKET_DATA.OPEN",
     "MARKET_DATA.CLOSE",
     "MARKET_DATA.HIGH",
     "MARKET_DATA.LOW",
     "MARKET_DATA.PRICE_IN_RANGE",
     "MARKET_DATA.VOLUME",
     "EXTERN.FIELD",
     "OPERATOR.CHANGE",
     "INDICATOR.HIGHEST",
     "INDICATOR.LOWEST",
     "MARKET_DATA.FIELD",
     "PORTFOLIO.EQUITY",
     "PORTFOLIO.EQUITY_PERCENT",
     "PORTFOLIO.DRAWDOWN",
     "INDICATOR.SMA",
     "INDICATOR.EMA",
     "INDICATOR.WMA",
     "INDICATOR.HMA",
     "INDICATOR.RMA",
     "INDICATOR.RSI",
     "INDICATOR.ROC",
     "INDICATOR.RVOL",
     "INDICATOR.STOCH",
     "INDICATOR.STOCH_RSI",
     "INDICATOR.MACD",
     "INDICATOR.TR",
     "INDICATOR.ATR",
     "INDICATOR.STDDEV",
     "INDICATOR.BB",
     "INDICATOR.KC",
     "INDICATOR.DC",
     "OPERATOR.ADD",
     "OPERATOR.SUBTRACT",
     "OPERATOR.MULTIPLY",
     "OPERATOR.DIVIDE",
     "OPERATOR.NEGATE",
     "OPERATOR.SQRT",
     "OPERATOR.PERCENTAGE",
     "OPERATOR.ABS_DIFF",
     "STOP_LOSS.AMOUNT",
     "TAKE_PROFIT.AMOUNT",
     "STOP_LOSS.PERCENT",
     "TAKE_PROFIT.PERCENT",
     "STOP_LOSS.ATR",
     "TAKE_PROFIT.ATR",
     "STOP_LOSS.ONE_R",
     "STOP_LOSS.R_MULTIPLE",
     "TAKE_PROFIT.R_MULTIPLE",
     "POSITION.INITIAL_ENTRY_PRICE",
     "POSITION.LATEST_ENTRY_PRICE",
     "POSITION.AVERAGE_PRICE",
     "POSITION.STOP_TARGET_REF_PRICE",
     "POSITION.DIRECTION",
     "POSITION.PYRAMIDING_LAYER",
     "POSITION.R_MULTIPLE",
     "LOGIC.ALL_OF",
     "LOGIC.ANY_OF",
     "LOGIC.NONE_OF",
     "LOGIC.AT_LEAST_N_OF",
     "LOGIC.AT_MOST_N_OF",
     "LOGIC.EXACTLY_N_OF",
     "LOGIC.ONE_OF",
     "LOGIC.ALWAYS",
     "LOGIC.NEVER",
     "COMPARISON.LESS_THAN",
     "COMPARISON.GREATER_THAN",
     "COMPARISON.LESS_EQUAL",
     "COMPARISON.GREATER_EQUAL",
     "COMPARISON.ABOVE_BY",
     "COMPARISON.ABOVE_BY_PERCENT",
     "COMPARISON.BELOW_BY",
     "COMPARISON.BELOW_BY_PERCENT",
     "COMPARISON.EQUAL",
     "COMPARISON.NOT_EQUAL",
     "COMPARISON.CROSSOVER",
     "COMPARISON.CROSSUNDER",
     "LOGIC.NOT",
     "LOGIC.AND",
     "LOGIC.OR",
     "LOGIC.XOR",
     "OPERATOR.SELECT_OUTPUT",
     "SERIES.REFERENCE",
     "VALUE.CONSTANT",
     "OPERATOR.LOOKBACK",
     "INPUT.NUMERIC",
     "CALL.MATCHES",
     "CALL.FIELD",
    };

    auto result = std::vector<ui::ComboEntry>{};
    result.reserve(ordered_ids.size());
    for(const auto& id : ordered_ids) {
      result.push_back(
       ui::ComboEntry{.id = id,
                      .title = get_series_node_title(id),
                      .category = get_series_node_category(id)});
      if(id == "MARKET_DATA.PRICE_IN_RANGE") {
        for(const auto operation : backtest::price_tick_operations) {
          result.push_back(
           ui::ComboEntry{.id = backtest::price_tick_node_id(operation),
                          .title = backtest::price_tick_node_title(operation),
                          .category = "Price & Volume"});
        }
      }
    }
    return result;
  }();

  return entries;
}

auto get_condition_node_id(const ErasedNode<StrategyContext>& node)
 -> std::string
{
  if(node_cast<backtest::CallMatchesNode>(node))
    return "CALL.MATCHES";
  if(node_cast<backtest::CallNode>(node))
    return "CALL.FIELD";
  if(node_cast<backtest::ExternFieldNode>(node))
    return "EXTERN.FIELD";
  if(node_cast<AllOfNode<StrategyContext>>(node)) {
    return "LOGIC.ALL_OF";
  } else if(node_cast<AnyOfNode<StrategyContext>>(node)) {
    return "LOGIC.ANY_OF";
  } else if(node_cast<NoneOfNode<StrategyContext>>(node)) {
    return "LOGIC.NONE_OF";
  } else if(node_cast<AtLeastNOfNode<StrategyContext>>(node)) {
    return "LOGIC.AT_LEAST_N_OF";
  } else if(node_cast<AtMostNOfNode<StrategyContext>>(node)) {
    return "LOGIC.AT_MOST_N_OF";
  } else if(node_cast<ExactlyNOfNode<StrategyContext>>(node)) {
    return "LOGIC.EXACTLY_N_OF";
  } else if(node_cast<OneOfNode<StrategyContext>>(node)) {
    return "LOGIC.ONE_OF";
  } else if(node_cast<TrueNode>(node)) {
    return "LOGIC.ALWAYS";
  } else if(node_cast<FalseNode>(node)) {
    return "LOGIC.NEVER";
  } else if(node_cast<LessThanNode<StrategyContext>>(node)) {
    return "COMPARISON.LESS_THAN";
  } else if(node_cast<GreaterThanNode<StrategyContext>>(node)) {
    return "COMPARISON.GREATER_THAN";
  } else if(node_cast<LessEqualNode<StrategyContext>>(node)) {
    return "COMPARISON.LESS_EQUAL";
  } else if(node_cast<GreaterEqualNode<StrategyContext>>(node)) {
    return "COMPARISON.GREATER_EQUAL";
  } else if(const auto id = get_offset_comparison_node_id(node); !id.empty()) {
    return std::string{id};
  } else if(node_cast<EqualNode<StrategyContext>>(node)) {
    return "COMPARISON.EQUAL";
  } else if(node_cast<NotEqualNode<StrategyContext>>(node)) {
    return "COMPARISON.NOT_EQUAL";
  } else if(node_cast<CrossoverNode<StrategyContext>>(node)) {
    return "COMPARISON.CROSSOVER";
  } else if(node_cast<CrossunderNode<StrategyContext>>(node)) {
    return "COMPARISON.CROSSUNDER";
  } else if(node_cast<LogicalNotNode<StrategyContext>>(node)) {
    return "LOGIC.NOT";
  } else if(node_cast<LogicalAndNode<StrategyContext>>(node)) {
    return "LOGIC.AND";
  } else if(node_cast<LogicalOrNode<StrategyContext>>(node)) {
    return "LOGIC.OR";
  } else if(node_cast<LogicalXorNode<StrategyContext>>(node)) {
    return "LOGIC.XOR";
  }

  return "UNKNOWN";
}

auto get_condition_node_title(const std::string& condition_id) -> std::string
{
  if(condition_id == "CALL.MATCHES")
    return "Call Matches";
  if(condition_id == "CALL.FIELD")
    return "Call Field";
  if(condition_id == "EXTERN.FIELD")
    return "External Field";
  if(condition_id == "LOGIC.ALL_OF") {
    return "All Of";
  } else if(condition_id == "LOGIC.ANY_OF") {
    return "Any Of";
  } else if(condition_id == "LOGIC.NONE_OF") {
    return "None Of";
  } else if(condition_id == "LOGIC.AT_LEAST_N_OF") {
    return "At Least N Of";
  } else if(condition_id == "LOGIC.AT_MOST_N_OF") {
    return "At Most N Of";
  } else if(condition_id == "LOGIC.EXACTLY_N_OF") {
    return "Exactly N Of";
  } else if(condition_id == "LOGIC.ONE_OF") {
    return "One Of";
  } else if(condition_id == "LOGIC.ALWAYS") {
    return "Always";
  } else if(condition_id == "LOGIC.NEVER") {
    return "Never";
  } else if(condition_id == "COMPARISON.LESS_THAN") {
    return "Less Than";
  } else if(condition_id == "COMPARISON.GREATER_THAN") {
    return "Greater Than";
  } else if(condition_id == "COMPARISON.LESS_EQUAL") {
    return "Less Equal";
  } else if(condition_id == "COMPARISON.GREATER_EQUAL") {
    return "Greater Equal";
  } else if(is_offset_comparison(condition_id)) {
    return get_series_node_title(condition_id);
  } else if(condition_id == "COMPARISON.EQUAL") {
    return "Equal";
  } else if(condition_id == "COMPARISON.NOT_EQUAL") {
    return "Not Equal";
  } else if(condition_id == "COMPARISON.CROSSOVER") {
    return "Crossover";
  } else if(condition_id == "COMPARISON.CROSSUNDER") {
    return "Crossunder";
  } else if(condition_id == "LOGIC.NOT") {
    return "Not";
  } else if(condition_id == "LOGIC.AND") {
    return "And";
  } else if(condition_id == "LOGIC.OR") {
    return "Or";
  } else if(condition_id == "LOGIC.XOR") {
    return "Xor";
  }

  return "Unknown";
}

auto get_condition_node_category(const std::string& condition_id) -> std::string
{
  static const auto category_by_id =
   std::unordered_map<std::string, std::string>{
    {"COMPARISON.EQUAL", "Comparison"},
    {"COMPARISON.NOT_EQUAL", "Comparison"},
    {"COMPARISON.GREATER_THAN", "Comparison"},
    {"COMPARISON.LESS_THAN", "Comparison"},
    {"COMPARISON.GREATER_EQUAL", "Comparison"},
    {"COMPARISON.ABOVE_BY", "Comparison"},
    {"COMPARISON.ABOVE_BY_PERCENT", "Comparison"},
    {"COMPARISON.BELOW_BY", "Comparison"},
    {"COMPARISON.BELOW_BY_PERCENT", "Comparison"},
    {"COMPARISON.LESS_EQUAL", "Comparison"},
    {"COMPARISON.CROSSOVER", "Crossover"},
    {"COMPARISON.CROSSUNDER", "Crossover"},
    {"LOGIC.ALL_OF", "Logic"},
    {"LOGIC.ANY_OF", "Logic"},
    {"LOGIC.NONE_OF", "Logic"},
    {"LOGIC.AT_LEAST_N_OF", "Logic"},
    {"LOGIC.AT_MOST_N_OF", "Logic"},
    {"LOGIC.EXACTLY_N_OF", "Logic"},
    {"LOGIC.ONE_OF", "Logic"},
    {"LOGIC.NOT", "Logic"},
    {"LOGIC.AND", "Logic"},
    {"LOGIC.OR", "Logic"},
    {"LOGIC.XOR", "Logic"},
    {"LOGIC.ALWAYS", "Fixed"},
    {"LOGIC.NEVER", "Fixed"},
    {"CALL.MATCHES", "Custom & Input"},
    {"CALL.FIELD", "Custom & Input"},
    {"EXTERN.FIELD", "Custom & Input"},
   };

  const auto it = category_by_id.find(condition_id);
  return it != category_by_id.end() ? it->second : "Other";
}

auto get_condition_node_combo_entries() -> const std::vector<ui::ComboEntry>&
{
  static const auto entries = [] {
    static const auto ordered_ids = std::vector<std::string>{
     "COMPARISON.EQUAL",
     "COMPARISON.NOT_EQUAL",
     "COMPARISON.GREATER_THAN",
     "COMPARISON.LESS_THAN",
     "COMPARISON.GREATER_EQUAL",
     "COMPARISON.ABOVE_BY",
     "COMPARISON.ABOVE_BY_PERCENT",
     "COMPARISON.BELOW_BY",
     "COMPARISON.BELOW_BY_PERCENT",
     "COMPARISON.LESS_EQUAL",
     "COMPARISON.CROSSOVER",
     "COMPARISON.CROSSUNDER",
     "LOGIC.ALL_OF",
     "LOGIC.ANY_OF",
     "LOGIC.NONE_OF",
     "LOGIC.AT_LEAST_N_OF",
     "LOGIC.AT_MOST_N_OF",
     "LOGIC.EXACTLY_N_OF",
     "LOGIC.ONE_OF",
     "LOGIC.NOT",
     "LOGIC.AND",
     "LOGIC.OR",
     "LOGIC.XOR",
     "LOGIC.ALWAYS",
     "LOGIC.NEVER",
     "CALL.MATCHES",
     "CALL.FIELD",
     "EXTERN.FIELD",
    };

    auto result = std::vector<ui::ComboEntry>{};
    result.reserve(ordered_ids.size());
    for(const auto& id : ordered_ids) {
      result.push_back(
       ui::ComboEntry{.id = id,
                      .title = get_condition_node_title(id),
                      .category = get_condition_node_category(id)});
    }
    return result;
  }();

  return entries;
}

auto get_default_condition_node(const std::string& condition_id)
 -> ErasedNode<StrategyContext>
{
  if(condition_id == "CALL.MATCHES")
    return backtest::CallMatchesNode{};
  if(condition_id == "CALL.FIELD")
    return backtest::CallNode{"", "field"};
  if(condition_id == "EXTERN.FIELD")
    return get_default_series_node(condition_id);
  if(condition_id == "LOGIC.ALL_OF") {
    return AllOfNode<StrategyContext>{};
  } else if(condition_id == "LOGIC.ANY_OF") {
    return AnyOfNode<StrategyContext>{};
  } else if(condition_id == "LOGIC.NONE_OF") {
    return NoneOfNode<StrategyContext>{};
  } else if(condition_id == "LOGIC.AT_LEAST_N_OF") {
    return AtLeastNOfNode<StrategyContext>{};
  } else if(condition_id == "LOGIC.AT_MOST_N_OF") {
    return AtMostNOfNode<StrategyContext>{};
  } else if(condition_id == "LOGIC.EXACTLY_N_OF") {
    return ExactlyNOfNode<StrategyContext>{};
  } else if(condition_id == "LOGIC.ONE_OF") {
    return OneOfNode<StrategyContext>{};
  } else if(condition_id == "LOGIC.ALWAYS") {
    return TrueNode{};
  } else if(condition_id == "LOGIC.NEVER") {
    return FalseNode{};
  } else if(condition_id == "COMPARISON.LESS_THAN") {
    return LessThanNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(condition_id == "COMPARISON.GREATER_THAN") {
    return GreaterThanNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(condition_id == "COMPARISON.LESS_EQUAL") {
    return LessEqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(condition_id == "COMPARISON.GREATER_EQUAL") {
    return GreaterEqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(is_offset_comparison(condition_id)) {
    return get_default_series_node(condition_id);
  } else if(condition_id == "COMPARISON.EQUAL") {
    return EqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(condition_id == "COMPARISON.NOT_EQUAL") {
    return NotEqualNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(condition_id == "COMPARISON.CROSSOVER") {
    return CrossoverNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(condition_id == "COMPARISON.CROSSUNDER") {
    return CrossunderNode<StrategyContext>{CloseNode{}, CloseNode{}};
  } else if(condition_id == "LOGIC.NOT") {
    return LogicalNotNode<StrategyContext>{FalseNode{}};
  } else if(condition_id == "LOGIC.AND") {
    return LogicalAndNode<StrategyContext>{FalseNode{}, FalseNode{}};
  } else if(condition_id == "LOGIC.OR") {
    return LogicalOrNode<StrategyContext>{FalseNode{}, FalseNode{}};
  } else if(condition_id == "LOGIC.XOR") {
    return LogicalXorNode<StrategyContext>{FalseNode{}, FalseNode{}};
  }

  throw std::invalid_argument{
   std::format("Unknown condition node id: {}", condition_id)};
}

enum class BooleanNodeType {
  Always,
  Never,
  GreaterThan,
  GreaterEqual,
  LessThan,
  LessEqual,
  Equal,
  NotEqual,
  And,
  Or,
  Xor,
  Not
};

enum class ScalarNodeType {
  Value,
  Equity,
  EquityPercent,
  Drawdown,
  StrategyPerformance,
  RequestedOrderPrice,
  RequestedOrderDirection,
  IsPyramidingOrder,
  RawRequestedQuantity,
  RawRequestedQuantityLimit,
  DrawdownAdjustedQuantity,
  DrawdownAdjustedQuantityLimit,
  RequestedQuantity,
  RequestedNotional,
  RequestedCost,
  EstimatedEntryFee,
  EstimatedOneRExitFee,
  RequestedOrderRiskDistance,
  RequestedPriceRisk,
  RequestedRiskWithFees,
  FrozenUnitQuantity
};

inline constexpr auto boolean_node_labels =
 std::array{"Always",
            "Never",
            "Greater than",
            "Greater than or equal",
            "Less than",
            "Less than or equal",
            "Equal",
            "Not equal",
            "All conditions (AND)",
            "Any condition (OR)",
            "Exactly one condition (XOR)",
            "Negate condition (NOT)"};

inline constexpr auto scalar_node_labels =
 std::array{"Constant",
            "Account equity",
            "Account equity percentage",
            "Account drawdown",
            "Strategy performance",
            "Requested order price",
            "Requested order direction",
            "Is pyramiding order",
            "Raw requested quantity",
            "Raw requested quantity limit",
            "Drawdown-adjusted quantity",
            "Drawdown-adjusted quantity limit",
            "Requested quantity",
            "Requested notional",
            "Requested cost",
            "Estimated entry fee",
            "Estimated 1R exit fee",
            "Requested order risk distance",
            "Requested price risk",
            "Requested risk with fees",
            "Frozen Unit quantity"};

auto boolean_node_type(const ErasedNode<EntryContext>& node) noexcept
 -> BooleanNodeType
{
  if(node_cast<FalseNode>(node)) {
    return BooleanNodeType::Never;
  }
  if(node_cast<GreaterThanNode<EntryContext>>(node)) {
    return BooleanNodeType::GreaterThan;
  }
  if(node_cast<GreaterEqualNode<EntryContext>>(node)) {
    return BooleanNodeType::GreaterEqual;
  }
  if(node_cast<LessThanNode<EntryContext>>(node)) {
    return BooleanNodeType::LessThan;
  }
  if(node_cast<LessEqualNode<EntryContext>>(node)) {
    return BooleanNodeType::LessEqual;
  }
  if(node_cast<EqualNode<EntryContext>>(node)) {
    return BooleanNodeType::Equal;
  }
  if(node_cast<NotEqualNode<EntryContext>>(node)) {
    return BooleanNodeType::NotEqual;
  }
  if(node_cast<LogicalAndNode<EntryContext>>(node)) {
    return BooleanNodeType::And;
  }
  if(node_cast<LogicalOrNode<EntryContext>>(node)) {
    return BooleanNodeType::Or;
  }
  if(node_cast<LogicalXorNode<EntryContext>>(node)) {
    return BooleanNodeType::Xor;
  }
  if(node_cast<LogicalNotNode<EntryContext>>(node)) {
    return BooleanNodeType::Not;
  }
  return node_cast<TrueNode>(node) ? BooleanNodeType::Always
                                   : static_cast<BooleanNodeType>(-1);
}

auto scalar_node_type(const ErasedNode<EntryContext>& node) noexcept
 -> ScalarNodeType
{
  if(node_cast<EquityNode>(node)) {
    return ScalarNodeType::Equity;
  }
  if(node_cast<EquityPercentNode>(node)) {
    return ScalarNodeType::EquityPercent;
  }
  if(node_cast<DrawdownNode>(node)) {
    return ScalarNodeType::Drawdown;
  }
  if(node_cast<StrategyPerformanceNode>(node)) {
    return ScalarNodeType::StrategyPerformance;
  }
#define PLUDUX_ENTRY_FILTER_SCALAR_TYPE(Node, Type) \
  if(node_cast<Node>(node)) {                       \
    return ScalarNodeType::Type;                    \
  }
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedOrderPriceNode, RequestedOrderPrice)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedOrderDirectionNode,
                                  RequestedOrderDirection)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(IsPyramidingOrderNode, IsPyramidingOrder)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RawRequestedQuantityNode,
                                  RawRequestedQuantity)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RawRequestedQuantityLimitNode,
                                  RawRequestedQuantityLimit)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(DrawdownAdjustedQuantityNode,
                                  DrawdownAdjustedQuantity)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(DrawdownAdjustedQuantityLimitNode,
                                  DrawdownAdjustedQuantityLimit)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedQuantityNode, RequestedQuantity)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedNotionalNode, RequestedNotional)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedCostNode, RequestedCost)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(EstimatedEntryFeeNode, EstimatedEntryFee)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(EstimatedOneRExitFeeNode,
                                  EstimatedOneRExitFee)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedOrderRiskDistanceNode,
                                  RequestedOrderRiskDistance)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedPriceRiskNode, RequestedPriceRisk)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(RequestedRiskWithFeesNode,
                                  RequestedRiskWithFees)
  PLUDUX_ENTRY_FILTER_SCALAR_TYPE(FrozenUnitQuantityNode, FrozenUnitQuantity)
#undef PLUDUX_ENTRY_FILTER_SCALAR_TYPE
  return node_cast<ValueNode>(node) ? ScalarNodeType::Value
                                    : static_cast<ScalarNodeType>(-1);
}

auto make_boolean_node(BooleanNodeType type) -> ErasedNode<EntryContext>
{
  const auto scalar = [] { return ErasedNode<EntryContext>{ValueNode{0.0}}; };
  const auto condition = [] { return ErasedNode<EntryContext>{TrueNode{}}; };
  switch(type) {
  case BooleanNodeType::Always:
    return ErasedNode<EntryContext>{TrueNode{}};
  case BooleanNodeType::Never:
    return ErasedNode<EntryContext>{FalseNode{}};
  case BooleanNodeType::GreaterThan:
    return ErasedNode<EntryContext>{
     GreaterThanNode<EntryContext>{scalar(), scalar()}};
  case BooleanNodeType::GreaterEqual:
    return ErasedNode<EntryContext>{
     GreaterEqualNode<EntryContext>{scalar(), scalar()}};
  case BooleanNodeType::LessThan:
    return ErasedNode<EntryContext>{
     LessThanNode<EntryContext>{scalar(), scalar()}};
  case BooleanNodeType::LessEqual:
    return ErasedNode<EntryContext>{
     LessEqualNode<EntryContext>{scalar(), scalar()}};
  case BooleanNodeType::Equal:
    return ErasedNode<EntryContext>{
     EqualNode<EntryContext>{scalar(), scalar()}};
  case BooleanNodeType::NotEqual:
    return ErasedNode<EntryContext>{
     NotEqualNode<EntryContext>{scalar(), scalar()}};
  case BooleanNodeType::And:
    return ErasedNode<EntryContext>{
     LogicalAndNode<EntryContext>{condition(), condition()}};
  case BooleanNodeType::Or:
    return ErasedNode<EntryContext>{
     LogicalOrNode<EntryContext>{condition(), condition()}};
  case BooleanNodeType::Xor:
    return ErasedNode<EntryContext>{
     LogicalXorNode<EntryContext>{condition(), condition()}};
  case BooleanNodeType::Not:
    return ErasedNode<EntryContext>{LogicalNotNode<EntryContext>{condition()}};
  }
  return ErasedNode<EntryContext>{TrueNode{}};
}

auto make_scalar_node(ScalarNodeType type) -> ErasedNode<EntryContext>
{
  switch(type) {
  case ScalarNodeType::Value:
    return ErasedNode<EntryContext>{ValueNode{0.0}};
  case ScalarNodeType::Equity:
    return ErasedNode<EntryContext>{EquityNode{}};
  case ScalarNodeType::EquityPercent:
    return ErasedNode<EntryContext>{EquityPercentNode{}};
  case ScalarNodeType::Drawdown:
    return ErasedNode<EntryContext>{DrawdownNode{}};
  case ScalarNodeType::StrategyPerformance:
    return ErasedNode<EntryContext>{
     StrategyPerformanceNode{StrategyPerformanceMetric::LifetimeCount}};
  case ScalarNodeType::RequestedOrderPrice:
    return ErasedNode<EntryContext>{RequestedOrderPriceNode{}};
  case ScalarNodeType::RequestedOrderDirection:
    return ErasedNode<EntryContext>{RequestedOrderDirectionNode{}};
  case ScalarNodeType::IsPyramidingOrder:
    return ErasedNode<EntryContext>{IsPyramidingOrderNode{}};
  case ScalarNodeType::RawRequestedQuantity:
    return ErasedNode<EntryContext>{RawRequestedQuantityNode{}};
  case ScalarNodeType::RawRequestedQuantityLimit:
    return ErasedNode<EntryContext>{RawRequestedQuantityLimitNode{}};
  case ScalarNodeType::DrawdownAdjustedQuantity:
    return ErasedNode<EntryContext>{DrawdownAdjustedQuantityNode{}};
  case ScalarNodeType::DrawdownAdjustedQuantityLimit:
    return ErasedNode<EntryContext>{DrawdownAdjustedQuantityLimitNode{}};
  case ScalarNodeType::RequestedQuantity:
    return ErasedNode<EntryContext>{RequestedQuantityNode{}};
  case ScalarNodeType::RequestedNotional:
    return ErasedNode<EntryContext>{RequestedNotionalNode{}};
  case ScalarNodeType::RequestedCost:
    return ErasedNode<EntryContext>{RequestedCostNode{}};
  case ScalarNodeType::EstimatedEntryFee:
    return ErasedNode<EntryContext>{EstimatedEntryFeeNode{}};
  case ScalarNodeType::EstimatedOneRExitFee:
    return ErasedNode<EntryContext>{EstimatedOneRExitFeeNode{}};
  case ScalarNodeType::RequestedOrderRiskDistance:
    return ErasedNode<EntryContext>{RequestedOrderRiskDistanceNode{}};
  case ScalarNodeType::RequestedPriceRisk:
    return ErasedNode<EntryContext>{RequestedPriceRiskNode{}};
  case ScalarNodeType::RequestedRiskWithFees:
    return ErasedNode<EntryContext>{RequestedRiskWithFeesNode{}};
  case ScalarNodeType::FrozenUnitQuantity:
    return ErasedNode<EntryContext>{FrozenUnitQuantityNode{}};
  }
  return ErasedNode<EntryContext>{ValueNode{0.0}};
}

template<std::size_t N>
auto entry_filter_entries(const std::array<const char*, N>& labels)
 -> std::vector<ui::ComboEntry>
{
  auto entries = std::vector<ui::ComboEntry>{};
  for(auto i = std::size_t{0}; i < labels.size(); ++i) {
    entries.push_back({std::to_string(i), labels[i], {}});
  }
  return entries;
}

auto risk_distance_entries() -> const std::vector<ui::ComboEntry>&
{
  static const auto entries = [] {
    auto options = std::vector<ui::ComboEntry>{};
    for(const auto* id : {"RISK_DISTANCE.AMOUNT",
                          "RISK_DISTANCE.PERCENT",
                          "RISK_DISTANCE.ATR"}) {
      options.push_back({id, get_series_node_title(id), {}});
    }
    return options;
  }();
  return entries;
}

enum class InputRole {
  Source,
  Reference,
  Period,
  Deviation,
  BandAtrPeriod,
  Multiplier,
  KPeriod,
  DPeriod,
  KSmooth,
  RsiPeriod,
  RsiSource,
  FastPeriod,
  SlowPeriod,
  SignalPeriod,
  Left,
  Right,
  Operand,
  PriceAmount,
  Percentage,
  RMultiple,
  OffsetAmount,
  OffsetPercent,
  Base,
  Count
};

template<typename TContext, typename TNode, typename TVisit>
void visit_numeric_inputs(TNode& node, TVisit&& visit)
{
  using Node = ErasedNode<TContext>;

  // Alternate spellings represent the same roles on comparisons and crossings.
  if constexpr(requires {
                 { node.target() } -> std::same_as<const Node&>;
               }) {
    visit(InputRole::Source, node.target(), [&](Node value) {
      node.target(std::move(value));
    });
  } else if constexpr(requires {
                        { node.source() } -> std::same_as<const Node&>;
                      }) {
    visit(InputRole::Source, node.source(), [&](Node value) {
      node.source(std::move(value));
    });
  }

  if constexpr(requires {
                 { node.threshold() } -> std::same_as<const Node&>;
               }) {
    visit(InputRole::Reference, node.threshold(), [&](Node value) {
      node.threshold(std::move(value));
    });
  } else if constexpr(requires {
                        { node.reference() } -> std::same_as<const Node&>;
                      }) {
    visit(InputRole::Reference, node.reference(), [&](Node value) {
      node.reference(std::move(value));
    });
  }

#define PLUDUX_VISIT_NODE_INPUT(Role, Method)                    \
  if constexpr(requires {                                        \
                 { node.Method() } -> std::same_as<const Node&>; \
               }) {                                              \
    visit(InputRole::Role, node.Method(), [&](Node value) {      \
      node.Method(std::move(value));                             \
    });                                                          \
  }
  PLUDUX_VISIT_NODE_INPUT(Period, period)
  PLUDUX_VISIT_NODE_INPUT(Deviation, stddev)
  PLUDUX_VISIT_NODE_INPUT(BandAtrPeriod, band_atr_period)
  PLUDUX_VISIT_NODE_INPUT(Multiplier, multiplier)
  PLUDUX_VISIT_NODE_INPUT(KPeriod, k_period)
  PLUDUX_VISIT_NODE_INPUT(DPeriod, d_period)
  PLUDUX_VISIT_NODE_INPUT(KSmooth, k_smooth)
  PLUDUX_VISIT_NODE_INPUT(RsiPeriod, rsi_period)
  PLUDUX_VISIT_NODE_INPUT(RsiSource, rsi_source)
  PLUDUX_VISIT_NODE_INPUT(FastPeriod, fast_period)
  PLUDUX_VISIT_NODE_INPUT(SlowPeriod, slow_period)
  PLUDUX_VISIT_NODE_INPUT(SignalPeriod, signal_period)
  PLUDUX_VISIT_NODE_INPUT(Left, left)
  PLUDUX_VISIT_NODE_INPUT(Right, right)
  PLUDUX_VISIT_NODE_INPUT(Operand, operand)
  PLUDUX_VISIT_NODE_INPUT(Base, base)
#undef PLUDUX_VISIT_NODE_INPUT

  if constexpr(std::same_as<TNode, SlAmountNode<TContext>> ||
               std::same_as<TNode, TpAmountNode<TContext>> ||
               std::same_as<TNode, RiskDistanceAmountNode<TContext>>) {
    visit(InputRole::PriceAmount, node.value(), [&](Node value) {
      node.value(std::move(value));
    });
  } else if constexpr(std::same_as<TNode, SlPercentNode<TContext>> ||
                      std::same_as<TNode, TpPercentNode<TContext>> ||
                      std::same_as<TNode, RiskDistancePercentNode<TContext>>) {
    visit(InputRole::Percentage, node.value(), [&](Node value) {
      node.value(std::move(value));
    });
  } else if constexpr(std::same_as<TNode, SlRMultipleNode<TContext>> ||
                      std::same_as<TNode, TpRMultipleNode<TContext>>) {
    visit(InputRole::RMultiple, node.value(), [&](Node value) {
      node.value(std::move(value));
    });
  }
}

template<typename TContext,
         bool ByPercent,
         ComparisonDirection Direction,
         typename TVisit>
void visit_numeric_inputs(
 OffsetComparisonNode<TContext, ByPercent, Direction>& node, TVisit&& visit)
{
  using Node = ErasedNode<TContext>;
  using Offset = OffsetComparisonNode<TContext, ByPercent, Direction>;
  visit(InputRole::Source, node.target(), [&](Node value) {
    node = Offset{std::move(value), node.reference(), node.amount()};
  });
  visit(InputRole::Reference, node.reference(), [&](Node value) {
    node = Offset{node.target(), std::move(value), node.amount()};
  });
  visit(ByPercent ? InputRole::OffsetPercent : InputRole::OffsetAmount,
        node.amount(),
        [&](Node value) {
          node = Offset{node.target(), node.reference(), std::move(value)};
        });
}

template<typename TRenderer, typename TContext>
void carry_inputs(ErasedNode<TContext>& before,
                  ErasedNode<TContext>& after,
                  bool condition_field)
{
  using Node = ErasedNode<TContext>;
  auto inputs = std::array<std::optional<Node>,
                           static_cast<std::size_t>(InputRole::Count)>{};
  auto conditions = std::vector<Node>{};
  auto ma_type = std::optional<MaNodeType>{};
  auto smoothing = std::optional<MaNodeType>{};
  auto call_tag = std::optional<std::string>{};
  TRenderer::visit(before, [&](auto& concrete) {
    visit_numeric_inputs<TContext>(
     concrete, [&](InputRole role, const Node& value, auto) {
       inputs[static_cast<std::size_t>(role)] = value;
     });
    if constexpr(requires { concrete.conditions(); }) {
      conditions = concrete.conditions();
    } else if constexpr(requires { concrete.first_condition(); }) {
      conditions = {concrete.first_condition(), concrete.second_condition()};
    } else if constexpr(requires { concrete.other_condition(); }) {
      conditions = {concrete.other_condition()};
    } else if(condition_field) {
      conditions = {before};
    }
    if constexpr(requires { concrete.ma_node_type(); }) {
      ma_type = concrete.ma_node_type();
    }
    if constexpr(requires { concrete.ma_smoothing_type(); }) {
      smoothing = concrete.ma_smoothing_type();
    }
    if constexpr(requires { concrete.tag(); }) {
      call_tag = concrete.tag();
    } else if constexpr(requires { concrete.tag; }) {
      call_tag = concrete.tag;
    }
  });
  TRenderer::visit(after, [&](auto& concrete) {
    visit_numeric_inputs<TContext>(
     concrete, [&](InputRole role, const Node&, auto set) {
       auto& input = inputs[static_cast<std::size_t>(role)];
       if(input) {
         set(std::move(*input));
       }
     });
    if(!conditions.empty()) {
      if constexpr(requires { concrete.conditions(); }) {
        concrete.conditions(std::move(conditions));
      } else if constexpr(requires { concrete.first_condition(); }) {
        concrete.first_condition(std::move(conditions.front()));
        if(conditions.size() > 1) {
          concrete.second_condition(std::move(conditions[1]));
        }
      } else if constexpr(requires { concrete.other_condition(); }) {
        concrete.other_condition(std::move(conditions.front()));
      }
    }
    if constexpr(requires { concrete.ma_node_type(MaNodeType{}); }) {
      if(ma_type) {
        concrete.ma_node_type(*ma_type);
      }
    }
    if constexpr(requires { concrete.ma_smoothing_type(MaNodeType{}); }) {
      if(smoothing) {
        concrete.ma_smoothing_type(*smoothing);
      }
    }
    if(call_tag) {
      if constexpr(requires { concrete.tag(std::string{}); }) {
        concrete.tag(std::move(*call_tag));
      } else if constexpr(requires { concrete.tag; }) {
        concrete.tag = std::move(*call_tag);
      }
    }
  });
}

} // namespace

export namespace ui {
enum class NodeField { Series, Condition, RiskDistance };
}

namespace {
using ui::NodeField;

const auto no_series = std::vector<std::string>{};
const auto no_renames = std::unordered_map<std::string, std::string>{};

class NodeEditor {
public:
  explicit NodeEditor(
   const std::vector<std::string>& series = no_series,
   const std::unordered_map<std::string, std::string>& renames = no_renames,
   bool entry_filter = false,
   std::function<void(std::string)> alert = {})
  : available_series_names_{series}
  , changed_series_names_{renames}
  , entry_filter_{entry_filter}
  , alert_{std::move(alert)}
  {
  }

  auto render(this NodeEditor& self,
              ErasedNode<StrategyContext>& node,
              NodeField field = NodeField::Series) -> bool
  {
    if(field == NodeField::Condition) {
      return self.edit<StrategyRenderer>(node,
                                         get_condition_node_id(node),
                                         get_condition_node_title,
                                         get_condition_node_combo_entries(),
                                         get_default_condition_node,
                                         true);
    }
    const auto& options = field == NodeField::RiskDistance
                           ? risk_distance_entries()
                           : get_series_node_combo_entries();
    return self.edit<StrategyRenderer>(
     node,
     get_series_node_id(node),
     get_series_node_title,
     options,
     [&](const std::string& id) -> std::optional<backtest::StrategyNode> {
       if(id == "SERIES.REFERENCE" && self.available_series_names_.empty()) {
         if(self.alert_) {
           self.alert_(
            "Cannot select a series reference when no other series are "
            "available.");
         }
         return std::nullopt;
       }
       return get_default_series_node(id);
     });
  }

  auto render(this NodeEditor& self,
              ErasedNode<EntryContext>& node,
              NodeField field = NodeField::Condition) -> bool
  {
    if(field == NodeField::Condition) {
      static const auto options = entry_filter_entries(boolean_node_labels);
      return self.edit_entry_filter(
       node, boolean_node_type(node), options, make_boolean_node, true);
    }
    static const auto options = entry_filter_entries(scalar_node_labels);
    return self.edit_entry_filter(
     node, scalar_node_type(node), options, make_scalar_node, false);
  }

  auto render(this NodeEditor& self,
              ErasedNode<ComparatorContext>& node,
              NodeField = NodeField::Series) -> bool
  {
    auto id = std::string{"UNKNOWN"};
    if(PortfolioRenderer::visit(node, [](const auto&) {})) {
      id = get_portfolio_comparator_node_id(node);
    }
    return self.edit<PortfolioRenderer>(
     node,
     id,
     get_series_node_title,
     get_portfolio_comparator_node_combo_entries(),
     get_default_portfolio_comparator_node);
  }

private:
  const std::vector<std::string>& available_series_names_;
  const std::unordered_map<std::string, std::string>& changed_series_names_;
  bool entry_filter_;
  std::function<void(std::string)> alert_;

  template<typename TRenderer,
           typename TContext,
           typename TTitle,
           typename TFactory>
  auto edit(this NodeEditor& self,
            ErasedNode<TContext>& node,
            const std::string& id,
            TTitle&& title,
            const std::vector<ui::ComboEntry>& options,
            TFactory&& make_node,
            bool condition_field = false) -> bool
  {
    ImGui::PushItemWidth(-FLT_MIN);
    auto changed = false;
    auto rendering_id = id;
    if(const auto selected =
        ui::searchable_combo("##node_type", id, title(id), options, true)) {
      auto replacement =
       std::optional<ErasedNode<TContext>>{make_node(*selected)};
      if(replacement) {
        carry_inputs<TRenderer>(node, *replacement, condition_field);
        node = std::move(*replacement);
        rendering_id = *selected;
        changed = true;
      }
    }

    // Keep room for a usable input even when expressions are deeply nested.
    const auto indentation =
     std::clamp(ImGui::GetContentRegionAvail().x - 156.0f,
                0.0f,
                ImGui::GetStyle().IndentSpacing);
    if(indentation > 0.0f) {
      ImGui::Indent(indentation);
    }
    // Key controls to the selected type so keyboard focus cannot move to a
    // different parameter when the node type changes.
    ImGui::PushID(rendering_id.c_str());
    changed |= TRenderer{}(node, self);
    ImGui::PopID();
    if(indentation > 0.0f) {
      ImGui::Unindent(indentation);
    }
    ImGui::PopItemWidth();
    return changed;
  }

  template<typename TType, typename TFactory>
  auto edit_entry_filter(this NodeEditor& self,
                         ErasedNode<EntryContext>& node,
                         TType type,
                         const std::vector<ui::ComboEntry>& options,
                         TFactory&& make_node,
                         bool condition_field) -> bool
  {
    const auto index = static_cast<int>(type);
    return self.edit<EntryRenderer>(
     node,
     std::to_string(index),
     [&](const std::string&) {
       return index < 0 ? std::string{"Unknown"} : options[index].title;
     },
     options,
     [&](const std::string& id) {
       return make_node(static_cast<TType>(std::stoi(id)));
     },
     condition_field);
  }

  template<typename TContext>
  auto field(this NodeEditor& self,
             const char* label,
             ErasedNode<TContext>& node,
             NodeField role) -> bool
  {
    ImGui::PushID(label);
    ui::field_label(label);
    const auto changed = self.render(node, role);
    ImGui::PopID();
    return changed;
  }

  template<typename TContext, typename TSetter>
  auto child(this NodeEditor& self,
             const char* label,
             const ErasedNode<TContext>& before,
             TSetter&& set,
             NodeField role = NodeField::Series) -> bool
  {
    auto edited = before;
    if(!self.field(label, edited, role)) {
      return false;
    }
    set(std::move(edited));
    return true;
  }

  template<typename TNode>
  friend auto pludux_tag_invoke(RenderNodeTag, NodeEditor&, TNode&) -> bool
  {
    return false;
  }

  template<typename TComparator, typename TContext>
  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                ComparisonNode<TComparator, TContext>& node)
   -> bool
  {
    auto changed = self.child("Target", node.target(), [&](auto child) {
      node.target(std::move(child));
    });
    changed |= self.child("Threshold", node.threshold(), [&](auto child) {
      node.threshold(std::move(child));
    });
    return changed;
  }

  template<typename TContext, bool ByPercent, ComparisonDirection Direction>
  friend auto
  pludux_tag_invoke(RenderNodeTag,
                    NodeEditor& self,
                    OffsetComparisonNode<TContext, ByPercent, Direction>& node)
   -> bool
  {
    auto target = node.target();
    auto reference = node.reference();
    auto amount = node.amount();
    auto changed = self.field("Target", target, NodeField::Series);
    changed |= self.field("Reference", reference, NodeField::Series);
    changed |=
     self.field(ByPercent ? "Percent" : "Gap", amount, NodeField::Series);
    if(changed) {
      node = OffsetComparisonNode<TContext, ByPercent, Direction>{
       std::move(target), std::move(reference), std::move(amount)};
    }
    return changed;
  }

  template<typename TNode>
    requires std::same_as<TNode, CrossoverNode<StrategyContext>> ||
             std::same_as<TNode, CrossunderNode<StrategyContext>>
  friend auto pludux_tag_invoke(RenderNodeTag, NodeEditor& self, TNode& node)
   -> bool
  {
    auto changed = self.child("Source", node.source(), [&](auto child) {
      node.source(std::move(child));
    });
    changed |= self.child("Reference", node.reference(), [&](auto child) {
      node.reference(std::move(child));
    });
    return changed;
  }

  template<typename TOperator, typename TContext>
  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                BinaryLogicalNode<TOperator, TContext>& node)
   -> bool
  {
    auto changed = self.child(
     "First condition",
     node.first_condition(),
     [&](auto child) { node.first_condition(std::move(child)); },
     NodeField::Condition);
    changed |= self.child(
     "Second condition",
     node.second_condition(),
     [&](auto child) { node.second_condition(std::move(child)); },
     NodeField::Condition);
    return changed;
  }

  template<typename TOperator, typename TContext>
  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                UnaryLogicalNode<TOperator, TContext>& node)
   -> bool
  {
    return self.child(
     "Condition",
     node.other_condition(),
     [&](auto child) { node.other_condition(std::move(child)); },
     NodeField::Condition);
  }

  template<typename TNode>
    requires std::same_as<TNode, AllOfNode<StrategyContext>> ||
             std::same_as<TNode, AnyOfNode<StrategyContext>> ||
             std::same_as<TNode, NoneOfNode<StrategyContext>> ||
             std::same_as<TNode, AtLeastNOfNode<StrategyContext>> ||
             std::same_as<TNode, AtMostNOfNode<StrategyContext>> ||
             std::same_as<TNode, ExactlyNOfNode<StrategyContext>> ||
             std::same_as<TNode, OneOfNode<StrategyContext>>
  friend auto pludux_tag_invoke(RenderNodeTag, NodeEditor& self, TNode& node)
   -> bool
  {
    auto changed = false;
    if constexpr(std::same_as<TNode, AtLeastNOfNode<StrategyContext>>) {
      auto minimum = node.minimum();
      ui::field_label("Minimum Passing Conditions");
      if(ui::input_uint32("##minimum_passing_conditions", minimum)) {
        node.minimum(minimum);
        changed = true;
      }
    } else if constexpr(std::same_as<TNode, AtMostNOfNode<StrategyContext>>) {
      auto maximum = node.maximum();
      ui::field_label("Maximum Passing Conditions");
      if(ui::input_uint32("##maximum_passing_conditions", maximum)) {
        node.maximum(maximum);
        changed = true;
      }
    } else if constexpr(std::same_as<TNode, ExactlyNOfNode<StrategyContext>>) {
      auto count = node.count();
      ui::field_label("Required Passing Conditions");
      if(ui::input_uint32("##required_passing_conditions", count)) {
        node.count(count);
        changed = true;
      }
    }
    auto conditions = node.conditions();
    for(auto i = std::size_t{0}; i < conditions.size(); ++i) {
      ImGui::PushID(static_cast<int>(i));
      changed |= self.field("Condition", conditions[i], NodeField::Condition);
      const auto remove =
       ui::right_aligned_button(PLUDUX_ICON_DELETE " Remove Condition");
      ImGui::PopID();
      if(remove) {
        conditions.erase(conditions.begin() + static_cast<std::ptrdiff_t>(i));
        changed = true;
        break;
      }
    }
    if(ImGui::Button(PLUDUX_ICON_ADD " Add Condition")) {
      conditions.emplace_back(FalseNode{});
      changed = true;
    }
    if(changed) {
      node.conditions(std::move(conditions));
    }
    return changed;
  }

  template<typename TOperator, typename TContext>
  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                BinaryOperatorNode<TOperator, TContext>& node)
   -> bool
  {
    auto changed = self.child(
     "Left", node.left(), [&](auto child) { node.left(std::move(child)); });
    changed |= self.child(
     "Right", node.right(), [&](auto child) { node.right(std::move(child)); });
    return changed;
  }

  template<typename TOperator, typename TContext>
  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                UnaryOperatorNode<TOperator, TContext>& node)
   -> bool
  {
    return self.child("Value", node.operand(), [&](auto child) {
      node.operand(std::move(child));
    });
  }

  template<typename TContext>
  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                LookbackNode<TContext>& node) -> bool
  {
    auto periods = node.period();
    ui::field_label("Periods");
    auto changed = ui::input_uint32("##lookback_periods", periods, 1);
    if(changed) {
      node.period(periods);
    }
    changed |= self.child("Source", node.source(), [&](auto child) {
      node.source(std::move(child));
    });
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                SelectOutputNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    {
      const auto output_options =
       std::vector<NodeOutput>{NodeOutput::UpperBand,
                               NodeOutput::MiddleBand,
                               NodeOutput::LowerBand,
                               NodeOutput::MacdLine,
                               NodeOutput::SignalLine,
                               NodeOutput::Histogram,
                               NodeOutput::KPercent,
                               NodeOutput::DPercent};

      const auto output_map = std::unordered_map<NodeOutput, std::string>{
       {NodeOutput::UpperBand, "Upper Band"},
       {NodeOutput::MiddleBand, "Middle Band"},
       {NodeOutput::LowerBand, "Lower Band"},
       {NodeOutput::MacdLine, "MACD Line"},
       {NodeOutput::SignalLine, "Signal Line"},
       {NodeOutput::Histogram, "Histogram"},
       {NodeOutput::KPercent, "%K"},
       {NodeOutput::DPercent, "%D"}};

      ui::field_label("Output");
      auto output = node.output();
      {
        const auto output_str = output_map.at(output);
        if(ImGui::BeginCombo("##output", output_str.c_str())) {
          for(auto output_option : output_options) {
            const auto output_option_str = output_map.at(output_option);
            const bool is_selected = output == output_option;
            if(ImGui::Selectable(output_option_str.c_str(), is_selected) &&
               !is_selected) {
              node.output(output_option);
              changed = true;
            }
          }
          ImGui::EndCombo();
        }
      }
    }
    {
      changed |= self.child("Source", node.source(), [&](auto child) {
        node.source(std::move(child));
      });
    }
    return changed;
  }

  friend auto
  pludux_tag_invoke(RenderNodeTag, NodeEditor& self, SeriesNode& node) -> bool
  {
    auto changed = false;
    if(self.changed_series_names_.contains(node.name())) {
      const auto new_name = self.changed_series_names_.at(node.name());
      node.name(new_name);
      changed = true;
    } else if(!node.name().empty() &&
              std::ranges::find(self.available_series_names_, node.name()) ==
               self.available_series_names_.end()) {
      node.name("");
      changed = true;
    }

    ui::field_label("Name");

    const auto display_name = node.name();
    if(ImGui::BeginCombo("##named_series", display_name.c_str())) {
      for(const auto& name_option : self.available_series_names_) {
        ImGui::PushID(name_option.c_str());

        const bool is_selected = display_name == name_option;
        if(ImGui::Selectable(name_option.c_str(), is_selected) &&
           !is_selected) {
          node.name(name_option);
          changed = true;
        }

        ImGui::PopID();
      }
      ImGui::EndCombo();
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                BbNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    ui::field_label("MA Type");
    {
      const auto ma_type_options = std::vector<MaNodeType>{MaNodeType::Sma,
                                                           MaNodeType::Ema,
                                                           MaNodeType::Wma,
                                                           MaNodeType::Hma,
                                                           MaNodeType::Rma};

      const auto get_ma_type_string =
       [](MaNodeType ma_type) static -> std::string {
        switch(ma_type) {
        case MaNodeType::Sma:
          return "SMA";
        case MaNodeType::Ema:
          return "EMA";
        case MaNodeType::Wma:
          return "WMA";
        case MaNodeType::Hma:
          return "HMA";
        case MaNodeType::Rma:
          return "RMA";
        }

        std::unreachable();
      };

      const auto ma_type_str = get_ma_type_string(node.ma_node_type());
      if(ImGui::BeginCombo("##ma_type", ma_type_str.c_str())) {
        for(const auto& ma_type_option : ma_type_options) {
          const auto ma_type_option_str = get_ma_type_string(ma_type_option);
          const bool is_selected = ma_type_str == ma_type_option_str;
          if(ImGui::Selectable(ma_type_option_str.c_str(), is_selected) &&
             !is_selected) {
            node.ma_node_type(ma_type_option);
            changed = true;
          }
        }
        ImGui::EndCombo();
      }
    }

    changed |= self.child("Period",
                          node.period(),

                          [&](auto child) { node.period(std::move(child)); });

    changed |= self.child("StdDev",
                          node.stddev(),

                          [&](auto child) { node.stddev(std::move(child)); });

    changed |= self.child("Source",
                          node.source(),

                          [&](auto child) { node.source(std::move(child)); });
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                KcNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    {
      changed |= self.child("Length", node.period(), [&](auto child) {
        node.period(std::move(child));
      });
    }
    {
      ui::field_label("MA Type");
      {
        const auto ma_type_options =
         std::unordered_map<MaNodeType, std::string>{{MaNodeType::Sma, "SMA"},
                                                     {MaNodeType::Ema, "EMA"},
                                                     {MaNodeType::Wma, "WMA"},
                                                     {MaNodeType::Hma, "HMA"},
                                                     {MaNodeType::Rma, "RMA"}};

        const auto ma_type_str = ma_type_options.at(node.ma_node_type());
        if(ImGui::BeginCombo("##kc_ma_type", ma_type_str.c_str())) {
          for(const auto& [ma_type_option, ma_type_option_str] :
              ma_type_options) {
            const bool is_selected = ma_type_str == ma_type_option_str;
            if(ImGui::Selectable(ma_type_option_str.c_str(), is_selected) &&
               !is_selected) {
              node.ma_node_type(ma_type_option);
              changed = true;
            }
          }
          ImGui::EndCombo();
        }
      }
    }
    {
      changed |= self.child("Source", node.source(), [&](auto child) {
        node.source(std::move(child));
      });
    }
    {
      ui::field_label("Band Type");
      {
        const auto band_type_options =
         std::unordered_map<KcBandNodeType, std::string>{
          {KcBandNodeType::Atr, "ATR"},
          {KcBandNodeType::Tr, "True Range"},
          {KcBandNodeType::RangeHighLow, "Range (High-Low)"}};

        const auto band_type_str = band_type_options.at(node.band_node_type());
        if(ImGui::BeginCombo("##kc_band_type", band_type_str.c_str())) {
          for(const auto& [band_type_option, band_type_option_str] :
              band_type_options) {
            const bool is_selected = band_type_str == band_type_option_str;
            if(ImGui::Selectable(band_type_option_str.c_str(), is_selected) &&
               !is_selected) {
              node.band_node_type(band_type_option);
              changed = true;
            }
          }
          ImGui::EndCombo();
        }
      }
    }
    {
      changed |=
       self.child("ATR Length", node.band_atr_period(), [&](auto child) {
         node.band_atr_period(std::move(child));
       });
    }
    {
      changed |= self.child("Multiplier", node.multiplier(), [&](auto child) {
        node.multiplier(std::move(child));
      });
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                DonchianChannelNode<StrategyContext>& node)
   -> bool
  {
    auto changed = false;
    {
      changed |= self.child("Length", node.period(), [&](auto child) {
        node.period(std::move(child));
      });
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                StochNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    {
      changed |= self.child("D Period", node.d_period(), [&](auto child) {
        node.d_period(std::move(child));
      });
    }
    {
      changed |= self.child("K Period", node.k_period(), [&](auto child) {
        node.k_period(std::move(child));
      });
    }
    {
      changed |= self.child("K Smooth", node.k_smooth(), [&](auto child) {
        node.k_smooth(std::move(child));
      });
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                StochRsiNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    {
      changed |= self.child("D Period", node.d_period(), [&](auto child) {
        node.d_period(std::move(child));
      });
    }
    {
      changed |= self.child("K Period", node.k_period(), [&](auto child) {
        node.k_period(std::move(child));
      });
    }
    {
      changed |= self.child("K Smooth", node.k_smooth(), [&](auto child) {
        node.k_smooth(std::move(child));
      });
    }
    {
      changed |= self.child("RSI Period", node.rsi_period(), [&](auto child) {
        node.rsi_period(std::move(child));
      });
    }
    {
      changed |= self.child("RSI Source", node.rsi_source(), [&](auto child) {
        node.rsi_source(std::move(child));
      });
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                RvolNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    changed |= self.child("Period",
                          node.period(),

                          [&](auto child) { node.period(std::move(child)); });
    return changed;
  }

  template<typename TNodeWithPeriod>
    requires std::same_as<TNodeWithPeriod, SmaNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, EmaNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, RmaNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, WmaNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, HmaNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, RsiNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, RocNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, HighestNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, LowestNode<StrategyContext>> ||
             std::same_as<TNodeWithPeriod, StddevNode<StrategyContext>>
  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                TNodeWithPeriod& node) -> bool
  {
    auto changed = false;
    changed |= self.child("Period",
                          node.period(),

                          [&](auto child) { node.period(std::move(child)); });

    changed |= self.child("Source",
                          node.source(),

                          [&](auto child) { node.source(std::move(child)); });
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                backtest::PriceTickNode& node) -> bool
  {
    auto changed = self.field("Price", node.price, NodeField::Series);
    if(node.operation == backtest::PriceTickOperation::Move)
      changed |= self.field("Ticks", node.ticks, NodeField::Series);
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                backtest::PriceInRangeNode& node) -> bool
  {
    auto changed = false;
    changed |= self.field("First Bound", node.first, NodeField::Series);

    changed |= self.field("Second Bound", node.second, NodeField::Series);
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                PercentageNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    {
      ui::field_label("Percent");
      auto percent = node.percent();
      ImGui::PushID("percent");
      if(ImGui::InputDouble("##percent", &percent, 0.1, 1.0, "%.2f")) {
        node.percent(std::move(percent));
        changed = true;
      }
      ImGui::PopID();
    }

    {
      changed |= self.child(
       "Base", node.base(), [&](auto child) { node.base(std::move(child)); });
    }
    return changed;
  }

  auto render_stop_target_value_node_params(this auto& self,
                                            auto& node,
                                            const char* label) -> bool
  {
    return self.child(
     label, node.value(), [&](auto value) { node.value(std::move(value)); });
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                RiskDistanceAmountNode<StrategyContext>& node)
   -> bool
  {
    return self.render_stop_target_value_node_params(node, "Amount");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                RiskDistancePercentNode<StrategyContext>& node)
   -> bool
  {
    return self.render_stop_target_value_node_params(node, "Percentage");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                SlAmountNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_value_node_params(node, "Amount");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                TpAmountNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_value_node_params(node, "Amount");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                SlPercentNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_value_node_params(node, "Percent");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                TpPercentNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_value_node_params(node, "Percent");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                SlRMultipleNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_value_node_params(node, "Multiple");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                TpRMultipleNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_value_node_params(node, "Multiple");
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                PositionRMultipleNode<StrategyContext>& node)
   -> bool
  {
    auto changed = false;
    changed |= self.child("Source",
                          node.source(),

                          [&](auto child) { node.source(std::move(child)); });
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                ChangeNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    changed |= self.child("Source",
                          node.source(),

                          [&](auto child) { node.source(std::move(child)); });
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag, NodeEditor& self, DataNode& node)
   -> bool
  {
    auto changed = false;
    ui::field_label("Field");
    auto field = node.field();
    if(ImGui::InputText("##field", &field)) {
      node.field(field);
      changed = true;
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                backtest::ExternFieldNode& node) -> bool
  {
    auto changed = false;
    ui::field_label("System reference");
    changed |= ImGui::InputText("##reference", &node.reference());
    ui::field_label("Field");
    changed |= ImGui::InputText("##field", &node.field());
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                StrategyPerformanceNode& node) -> bool
  {
    auto changed = false;
    static constexpr auto labels =
     std::array{"Lifetime completed positions",
                "Effective completed positions",
                "Frequentist win rate",
                "Frequentist break-even rate",
                "Frequentist loss rate",
                "Current winning streak",
                "Current losing streak",
                "Maximum winning streak",
                "Maximum losing streak",
                "Mean return",
                "Return standard deviation",
                "Bayesian win probability",
                "Bayesian win probability lower 95%",
                "Bayesian win probability upper 95%",
                "Bayesian winning payoff",
                "Bayesian winning payoff lower 95%",
                "Bayesian winning payoff upper 95%",
                "Bayesian losing payoff",
                "Bayesian losing payoff lower 95%",
                "Bayesian losing payoff upper 95%"};
    auto metric = static_cast<int>(node.metric());
    ui::field_label("Metric");
    if(ImGui::Combo("##strategy_performance_metric",
                    &metric,
                    labels.data(),
                    static_cast<int>(labels.size()))) {
      node =
       StrategyPerformanceNode{static_cast<StrategyPerformanceMetric>(metric)};
      changed = true;
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                MacdNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    {
      changed |= self.child("Fast Period", node.fast_period(), [&](auto child) {
        node.fast_period(std::move(child));
      });
    }
    {
      changed |= self.child("Slow Period", node.slow_period(), [&](auto child) {
        node.slow_period(std::move(child));
      });
    }
    {
      changed |=
       self.child("Signal Period", node.signal_period(), [&](auto child) {
         node.signal_period(std::move(child));
       });
    }
    {
      changed |= self.child("Source", node.source(), [&](auto child) {
        node.source(std::move(child));
      });
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                AtrNode<StrategyContext>& node) -> bool
  {
    auto changed = false;
    changed |= self.child("Period",
                          node.period(),

                          [&](auto child) { node.period(std::move(child)); });

    ui::field_label("Smoothing");

    const auto ma_types = std::unordered_map<MaNodeType, std::string>{
     {MaNodeType::Sma, "SMA"},
     {MaNodeType::Ema, "EMA"},
     {MaNodeType::Wma, "WMA"},
     {MaNodeType::Hma, "HMA"},
     {MaNodeType::Rma, "RMA"},
    };

    const auto current_ma_title = ma_types.at(node.ma_smoothing_type());
    if(ImGui::BeginCombo("##atr_smoothing_type", current_ma_title.c_str())) {
      for(const auto& [ma_type, ma_title] : ma_types) {
        const bool is_selected = node.ma_smoothing_type() == ma_type;
        if(ImGui::Selectable(ma_title.c_str(), is_selected) && !is_selected) {
          node.ma_smoothing_type(ma_type);
          changed = true;
        }
      }
      ImGui::EndCombo();
    }
    return changed;
  }

  auto render_stop_target_atr_node_params(this auto& self, auto& node) -> bool
  {
    auto changed = false;
    changed |= self.child("Period",
                          node.period(),

                          [&](auto child) { node.period(std::move(child)); });

    changed |=
     self.child("Multiplier",
                node.multiplier(),

                [&](auto child) { node.multiplier(std::move(child)); });

    ui::field_label("Smoothing");

    const auto ma_types = std::unordered_map<MaNodeType, std::string>{
     {MaNodeType::Sma, "SMA"},
     {MaNodeType::Ema, "EMA"},
     {MaNodeType::Wma, "WMA"},
     {MaNodeType::Hma, "HMA"},
     {MaNodeType::Rma, "RMA"},
    };

    const auto current_ma_title = ma_types.at(node.ma_smoothing_type());
    if(ImGui::BeginCombo("##atr_smoothing_type", current_ma_title.c_str())) {
      for(const auto& [ma_type, ma_title] : ma_types) {
        const bool is_selected = node.ma_smoothing_type() == ma_type;
        if(ImGui::Selectable(ma_title.c_str(), is_selected) && !is_selected) {
          node.ma_smoothing_type(ma_type);
          changed = true;
        }
      }
      ImGui::EndCombo();
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                RiskDistanceAtrNode<StrategyContext>& node)
   -> bool
  {
    return self.render_stop_target_atr_node_params(node);
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                SlAtrNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_atr_node_params(node);
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                TpAtrNode<StrategyContext>& node) -> bool
  {
    return self.render_stop_target_atr_node_params(node);
  }

  friend auto
  pludux_tag_invoke(RenderNodeTag, NodeEditor& self, ValueNode& node) -> bool
  {
    auto changed = false;
    ui::field_label("Value");
    auto value = node.value();
    if(ImGui::InputDouble("##value",
                          &value,
                          self.entry_filter_ ? 0.01 : 0.1,
                          self.entry_filter_ ? 0.1 : 1.0,
                          self.entry_filter_ ? "%.6f" : "%.2f")) {
      node.value(value);
      changed = true;
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                backtest::CallMatchesNode& node) -> bool
  {
    auto changed = false;
    ui::field_label("Tag", "Leave blank to match untagged Call records.");
    changed |= ImGui::InputText("##call_tag", &node.tag);
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                backtest::CallNode& node) -> bool
  {
    auto changed = false;
    auto tag = node.tag();
    ui::field_label("Tag", "Leave blank to match untagged Call records.");
    if(ImGui::InputText("##call_tag", &tag)) {
      node.tag(std::move(tag));
      changed = true;
    }
    auto field = node.field();
    ui::field_label(
     "Call field",
     "This setup maps the field to a column in the selected Call.");
    if(ImGui::InputText("##call_field", &field)) {
      node.field(std::move(field));
      changed = true;
    }
    ui::field_label(
     "Call record",
     "Automatic uses the entry record while the position is open. "
     "Current Candle uses the record for the candle being evaluated.");
    auto source = static_cast<int>(node.source());
    if(ImGui::Combo("##call_source", &source, "Automatic\0Current Candle\0")) {
      node.source(static_cast<backtest::CallNode::Source>(source));
      changed = true;
    }
    ui::field_label("Number format");
    constexpr const char* formats[] = {
     "Decimal", "Signed Integer", "Unsigned Integer"};
    auto format = static_cast<int>(node.representation());
    if(ImGui::Combo("##call_format", &format, formats, IM_ARRAYSIZE(formats))) {
      node.representation(
       static_cast<backtest::CallNode::Representation>(format));
      changed = true;
    }
    return changed;
  }

  friend auto pludux_tag_invoke(RenderNodeTag,
                                NodeEditor& self,
                                NumericInputNode& node) -> bool
  {
    auto changed = false;
    ui::field_label(
     "Input label",
     "This label identifies the adjustable value in each strategy that uses "
     "the strategy.");

    auto input_label = node.label();
    if(ImGui::InputTextWithHint(
        "##input_label", "Shown in the Strategy editor", &input_label)) {
      node.label(std::move(input_label));
      changed = true;
    }

    auto input_representation = node.representation();
    auto formatted_value = node.value();
    auto value_changed = false;

    constexpr std::array<const char*, 3> input_types{
     "Decimal", "Signed Integer", "Unsigned Integer"};
    auto selected_type_index = static_cast<int>(input_representation);

    ui::field_label(
     "Number format",
     "Choose Decimal for fractional values, or an integer format for whole "
     "numbers only.");
    if(ImGui::Combo("##input_type",
                    &selected_type_index,
                    input_types.data(),
                    static_cast<int>(input_types.size()))) {
      input_representation =
       static_cast<pludux::NumericInputNode::ValueRepresentation>(
        selected_type_index);
      node.representation(input_representation);
      changed = true;
      value_changed = true;
    }

    ui::field_label("Value");
    if(input_representation ==
       pludux::NumericInputNode::ValueRepresentation::Decimal) {
      auto editable = formatted_value;
      if(ImGui::InputDouble("##input_value", &editable)) {
        formatted_value = editable;
        value_changed = true;
      }
    } else if(input_representation ==
              pludux::NumericInputNode::ValueRepresentation::SignedInteger) {
      auto editable = static_cast<std::int64_t>(formatted_value);
      if(ImGui::InputScalar("##input_value", ImGuiDataType_S64, &editable)) {
        formatted_value = static_cast<double>(editable);
        value_changed = true;
      }
    } else {
      auto editable = static_cast<std::uint64_t>(formatted_value);
      if(ImGui::InputScalar("##input_value", ImGuiDataType_U64, &editable)) {
        formatted_value = static_cast<double>(editable);
        value_changed = true;
      }
    }

    if(value_changed) {
      node.value(formatted_value);
      changed = true;
    }
    return changed;
  }
};

} // namespace

export namespace ui {

auto render_node(
 backtest::StrategyNode& node,
 const std::vector<std::string>& available_series,
 const std::unordered_map<std::string, std::string>& renamed_series,
 NodeField field,
 std::function<void(std::string)> alert) -> bool
{
  auto editor =
   NodeEditor{available_series, renamed_series, false, std::move(alert)};
  return editor.render(node, field);
}

auto render_node(ErasedNode<backtest::EntryFilterMethodContext>& node) -> bool
{
  auto editor = NodeEditor{no_series, no_renames, true};
  return editor.render(node);
}

auto render_node(backtest::ComparatorNode& node) -> bool
{
  auto editor = NodeEditor{};
  return editor.render(node);
}

} // namespace ui

} // namespace pludux::apps
