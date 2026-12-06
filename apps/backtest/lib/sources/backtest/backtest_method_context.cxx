module;

#include <map>

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

export module pludux.backtest:backtest_method_context;

import pludux;
import :calls;
import :external_asset_data;
import :market;

export namespace pludux::backtest {

class RequestedOrderPriceNode;
class RequestedOrderDirectionNode;
class IsPyramidingOrderNode;
class RawRequestedQuantityNode;
class RawRequestedQuantityLimitNode;
class DrawdownAdjustedQuantityNode;
class DrawdownAdjustedQuantityLimitNode;
class RequestedQuantityNode;
class RequestedNotionalNode;
class RequestedCostNode;
class EstimatedEntryFeeNode;
class EstimatedOneRExitFeeNode;
class RequestedOrderRiskDistanceNode;
class RequestedPriceRiskNode;
class RequestedRiskWithFeesNode;
class FrozenUnitQuantityNode;

class BacktestAccountState {
public:
  BacktestAccountState() = default;

  BacktestAccountState(double capital,
                       double unrealized_pnl,
                       double peak_equity,
                       double initial_capital) noexcept
  : capital_{capital}
  , unrealized_pnl_{unrealized_pnl}
  , peak_equity_{peak_equity}
  , initial_capital_{initial_capital}
  {
  }

  auto capital(this const BacktestAccountState& self) noexcept -> double
  {
    return self.capital_;
  }

  auto unrealized_pnl(this const BacktestAccountState& self) noexcept -> double
  {
    return self.unrealized_pnl_;
  }

  auto equity(this const BacktestAccountState& self) noexcept -> double
  {
    return self.capital_ + self.unrealized_pnl_;
  }

  auto peak_equity(this const BacktestAccountState& self) noexcept -> double
  {
    return self.peak_equity_;
  }

  auto effective_peak_equity(this const BacktestAccountState& self) noexcept
   -> double
  {
    return std::max(self.peak_equity_, self.equity());
  }

  auto initial_capital(this const BacktestAccountState& self) noexcept -> double
  {
    return self.initial_capital_;
  }

  void capital(this BacktestAccountState& self, double capital) noexcept
  {
    self.capital_ = capital;
  }

  void unrealized_pnl(this BacktestAccountState& self,
                      double unrealized_pnl) noexcept
  {
    self.unrealized_pnl_ = unrealized_pnl;
  }

  void peak_equity(this BacktestAccountState& self, double peak_equity) noexcept
  {
    self.peak_equity_ = peak_equity;
  }

  void update_peak_to_current_equity(this BacktestAccountState& self) noexcept
  {
    self.peak_equity(self.effective_peak_equity());
  }

  auto equity_percent(this const BacktestAccountState& self) noexcept -> double
  {
    if(self.initial_capital_ == 0.0) {
      return std::numeric_limits<double>::quiet_NaN();
    }

    return self.equity() / self.initial_capital_ * 100.0;
  }

  auto drawdown(this const BacktestAccountState& self) noexcept -> double
  {
    const auto peak_equity = self.effective_peak_equity();
    return peak_equity ? (peak_equity - self.equity()) / peak_equity * 100.0
                       : 0.0;
  }

  auto drawdown_ratio(this const BacktestAccountState& self) noexcept -> double
  {
    return self.drawdown() / 100.0;
  }

  auto operator==(const BacktestAccountState& other) const noexcept
   -> bool = default;

private:
  double capital_{std::numeric_limits<double>::quiet_NaN()};
  double unrealized_pnl_{std::numeric_limits<double>::quiet_NaN()};
  double peak_equity_{std::numeric_limits<double>::quiet_NaN()};
  double initial_capital_{std::numeric_limits<double>::quiet_NaN()};
};

class BacktestMethodContext;
using StrategyNode = ErasedNode<BacktestMethodContext>;
using StrategyMethod = ErasedSeriesMethod<BacktestMethodContext>;
using StrategyMethodRegistry = OrderedNamedRegistry<StrategyMethod>;

class BacktestMethodContext {
public:
  template<typename TNode>
  static consteval auto node_admissible() -> bool
  {
    using Node = std::remove_cvref_t<TNode>;
    return !(std::same_as<Node, RequestedOrderPriceNode> ||
             std::same_as<Node, RequestedOrderDirectionNode> ||
             std::same_as<Node, IsPyramidingOrderNode> ||
             std::same_as<Node, RawRequestedQuantityNode> ||
             std::same_as<Node, RawRequestedQuantityLimitNode> ||
             std::same_as<Node, DrawdownAdjustedQuantityNode> ||
             std::same_as<Node, DrawdownAdjustedQuantityLimitNode> ||
             std::same_as<Node, RequestedQuantityNode> ||
             std::same_as<Node, RequestedNotionalNode> ||
             std::same_as<Node, RequestedCostNode> ||
             std::same_as<Node, EstimatedEntryFeeNode> ||
             std::same_as<Node, EstimatedOneRExitFeeNode> ||
             std::same_as<Node, RequestedOrderRiskDistanceNode> ||
             std::same_as<Node, RequestedPriceRiskNode> ||
             std::same_as<Node, RequestedRiskWithFeesNode> ||
             std::same_as<Node, FrozenUnitQuantityNode>);
  }

  BacktestMethodContext(const StrategyMethodRegistry& series_methods,
                        SeriesEvaluationResults& series_evaluation_results,
                        std::size_t current_index,
                        const BacktestAccountState& account_state,
                        std::size_t pyramiding_layer,
                        const EntryCalls* calls = nullptr,
                        SeriesEvaluationResults* call_cache = nullptr,
                        const ExternalAssetData* external_data = nullptr,
                        SeriesEvaluationResults* retrospective_cache = nullptr,
                        const Market* market = nullptr) noexcept
  : series_methods_{series_methods}
  , series_evaluation_results_{series_evaluation_results}
  , current_index_{current_index}
  , account_state_{account_state}
  , pyramiding_layer_{pyramiding_layer}
  , calls_{calls}
  , bound_call_fields_{calls != nullptr}
  , call_cache_{call_cache}
  , external_data_{external_data}
  , retrospective_cache_{retrospective_cache}
  , market_{market}
  {
  }

  auto market(this const BacktestMethodContext& self) noexcept -> const Market&
  {
    static const auto default_market = Market{};
    return self.market_ ? *self.market_ : default_market;
  }

  auto call_series_method(this const BacktestMethodContext& self,
                          const std::string& name,
                          AssetSnapshot asset_snapshot) noexcept -> double
  {
    if(const auto method_opt = self.series_methods_.get(name);
       method_opt.has_value()) {
      return evaluate_series_method(method_opt.value(), asset_snapshot, self);
    }
    return std::numeric_limits<double>::quiet_NaN();
  }

  auto call_series_method(this const BacktestMethodContext& self,
                          const std::string& name,
                          AssetSnapshot asset_snapshot,
                          MethodOutput output) noexcept -> double
  {
    if(const auto method_opt = self.series_methods_.get(name);
       method_opt.has_value()) {
      return evaluate_series_method(
       output, method_opt.value(), asset_snapshot, self);
    }
    return std::numeric_limits<double>::quiet_NaN();
  }

  auto get_series_result(this const BacktestMethodContext& self,
                         const std::string& name,
                         std::size_t result_index) noexcept -> double
  {
    const auto& method_opt = self.series_methods_.get(name);
    if(!method_opt.has_value()) {
      return std::numeric_limits<double>::quiet_NaN();
    }
    if(const auto results_opt = self.series_evaluation_results_.results(name);
       results_opt.has_value()) {
      const auto& results = results_opt.value().get();
      if(result_index < results.size()) {
        return results[result_index];
      }
    }
    if(const auto results_opt =
        self.series_evaluation_results_.results(method_opt.value());
       results_opt.has_value()) {
      const auto& results = results_opt.value().get();
      if(result_index < results.size()) {
        return results[result_index];
      }
    }
    return std::numeric_limits<double>::quiet_NaN();
  }

  auto get_series_results(this BacktestMethodContext& self,
                          const auto& method_key) noexcept
   -> std::vector<double>&
  {
    auto& cache = self.entry_cache_           ? *self.entry_cache_
                  : self.retrospective_cache_ ? *self.retrospective_cache_
                   : self.calls_ && self.call_cache_
                     ? *self.call_cache_
                     : self.series_evaluation_results_;
    const auto results_opt = cache.results(method_key);
    if(!results_opt.has_value()) {
      cache.results(method_key, {});
    }
    return cache.results(method_key).value();
  }

  bool evaluate_series_inline(this const BacktestMethodContext& self,
                              AssetSnapshot snapshot) noexcept
  {
    if(self.signal_root_lookback_)
      return snapshot.lookback() == *self.signal_root_lookback_;
    return self.calls_ && !self.calls_->empty();
  }

  void use_call_table(this BacktestMethodContext& self,
                      const CallValues* calls) noexcept
  {
    self.call_lookup_ = calls;
  }

  void use_execution_candle(this BacktestMethodContext& self,
                            AssetSnapshot candle) noexcept
  {
    self.execution_candle_.emplace(candle);
  }

  void use_signal_view(this BacktestMethodContext& self,
                       AssetSnapshot market,
                       SeriesEvaluationResults& cache) noexcept
  {
    self.signal_root_lookback_ = market.lookback();
    self.entry_cache_ = &cache;
  }

  auto bound_calls(this const BacktestMethodContext& self) noexcept
   -> const EntryCalls*
  {
    return self.calls_;
  }

  void bind_calls(this BacktestMethodContext& self,
                  const EntryCalls* rows,
                  std::size_t decision_index) noexcept
  {
    self.calls_ = rows;
    self.bound_call_fields_ = true;
    self.current_index_ = decision_index;
  }

  void use_entry_fields(this BacktestMethodContext& self,
                        SeriesEvaluationResults& cache) noexcept
  {
    self.calls_ = nullptr;
    self.bound_call_fields_ = false;
    self.entry_cache_ = &cache;
  }

  bool call_matches(this const BacktestMethodContext& self,
                    const std::string& tag,
                    AssetSnapshot snapshot)
  {
    const auto* row = self.call_at(tag, snapshot);
    self.remember_call(row);
    return row != nullptr;
  }

  auto call_value(this const BacktestMethodContext& self,
                  const std::string& tag,
                  const std::string& field,
                  AssetSnapshot snapshot,
                  bool current_candle) -> double
  {
    const auto* row = self.bound_call_fields_ && !current_candle
                       ? self.bound_call(tag)
                       : self.call_at(tag, snapshot);
    if(row) {
      if(const auto value = row->fields.find(field);
         value != row->fields.end()) {
        self.remember_call(row);
        return value->second;
      }
    }
    return std::numeric_limits<double>::quiet_NaN();
  }

  void use_touch_view(this BacktestMethodContext& self) noexcept
  {
    self.touch_view_ = true;
  }

  auto external_value(this const BacktestMethodContext& self,
                      const std::string& reference,
                      const std::string& field,
                      AssetSnapshot snapshot) noexcept -> double
  {
    const auto visible_snapshot =
     (self.touch_view_ || self.retrospective_cache_) &&
       snapshot.index() == self.current_index_
      ? snapshot[1]
      : snapshot;
    return self.external_data_ && visible_snapshot.size() != 0
            ? self.external_data_->value(
               reference, field, visible_snapshot.datetime())
            : std::numeric_limits<double>::quiet_NaN();
  }

  struct SignalResult {
    bool triggered{};
    EntryCalls calls;
  };

  auto entry_signal(this const BacktestMethodContext& self,
                    const auto& method,
                    AssetSnapshot snapshot) -> SignalResult
  {
    const auto candle = self.execution_candle_.value_or(snapshot);
    const auto track = self.call_lookup_ && candle.size() != 0 &&
                       self.call_lookup_->contains(candle.datetime());
    return self.evaluate_condition(method, snapshot, track);
  }

  bool evaluate_signal(this const BacktestMethodContext& self,
                       const auto& method,
                       AssetSnapshot snapshot)
  {
    const auto result =
     self.evaluate_condition(method, snapshot, self.signal_calls_ != nullptr);
    self.remember_calls(result.calls);
    return result.triggered;
  }

  bool evaluate_conditions(this const BacktestMethodContext& self,
                           const auto& conditions,
                           AssetSnapshot snapshot,
                           bool all)
  {
    return self.evaluate_at_least_conditions(
     conditions, snapshot, all ? conditions.size() : 1);
  }

  bool evaluate_at_least_conditions(this const BacktestMethodContext& self,
                                    const auto& conditions,
                                    AssetSnapshot snapshot,
                                    std::size_t minimum)
  {
    return self.evaluate_counted_conditions(
     conditions, snapshot, minimum, false);
  }

  bool evaluate_exactly_conditions(this const BacktestMethodContext& self,
                                   const auto& conditions,
                                   AssetSnapshot snapshot,
                                   std::size_t count)
  {
    return self.evaluate_counted_conditions(conditions, snapshot, count, true);
  }

private:
  bool evaluate_counted_conditions(this const BacktestMethodContext& self,
                                   const auto& conditions,
                                   AssetSnapshot snapshot,
                                   std::size_t count,
                                   bool exact)
  {
    auto remaining = conditions.size();
    if(count > remaining) {
      return false;
    }
    if(!exact && count == 0) {
      return true;
    }
    const auto track_calls = self.signal_calls_ != nullptr;
    auto passing_calls = EntryCalls{};
    auto failing_calls = EntryCalls{};
    auto passing = std::size_t{0};
    for(const auto& method : conditions) {
      const auto result =
       self.evaluate_condition(method, snapshot, track_calls);
      passing += result.triggered;
      --remaining;
      if(track_calls) {
        append_calls(result.triggered ? passing_calls : failing_calls,
                     result.calls);
      } else if(passing + remaining < count ||
                (exact ? passing > count : passing >= count)) {
        break;
      }
    }
    const auto enough = passing >= count;
    const auto triggered = enough && (!exact || passing == count);
    self.remember_calls(enough ? passing_calls : failing_calls);
    if(exact && triggered) {
      self.remember_calls(failing_calls);
    }
    return triggered;
  }

public:
  template<typename Operation>
  bool evaluate_binary_condition(this const BacktestMethodContext& self,
                                 Operation op,
                                 const auto& first,
                                 const auto& second,
                                 AssetSnapshot snapshot)
  {
    const auto left =
     self.evaluate_condition(first, snapshot, self.signal_calls_ != nullptr);
    const auto right =
     self.evaluate_condition(second, snapshot, self.signal_calls_ != nullptr);
    const auto triggered = op(left.triggered, right.triggered);
    if constexpr(std::same_as<Operation, std::logical_and<>> ||
                 std::same_as<Operation, std::logical_or<>>) {
      if(left.triggered == triggered)
        self.remember_calls(left.calls);
      if(right.triggered == triggered)
        self.remember_calls(right.calls);
    } else {
      self.remember_calls(left.calls);
      self.remember_calls(right.calls);
    }
    return triggered;
  }

  auto index(this const BacktestMethodContext& self) noexcept -> std::size_t
  {
    return self.current_index_;
  }

  auto equity(this const BacktestMethodContext& self) noexcept -> double
  {
    return self.account_state_.equity();
  }

  auto equity_percent(this const BacktestMethodContext& self) noexcept -> double
  {
    return self.account_state_.equity_percent();
  }

  auto drawdown(this const BacktestMethodContext& self) noexcept -> double
  {
    return self.account_state_.drawdown();
  }

  auto pyramiding_layer(this const BacktestMethodContext& self) noexcept
   -> std::size_t
  {
    return self.pyramiding_layer_;
  }

  auto with_position_reference(this const BacktestMethodContext& self,
                               double reference_price,
                               double direction) noexcept
   -> BacktestMethodContext
  {
    return self.with_position_prices(reference_price,
                                     reference_price,
                                     reference_price,
                                     reference_price,
                                     direction);
  }

  auto with_position_prices(this const BacktestMethodContext& self,
                            double initial_entry_price,
                            double latest_entry_price,
                            double average_price,
                            double reference_price,
                            double direction) noexcept -> BacktestMethodContext
  {
    auto context = self;
    context.position_initial_entry_price_ = initial_entry_price;
    context.position_latest_entry_price_ = latest_entry_price;
    context.position_average_price_ = average_price;
    context.position_reference_price_ = reference_price;
    context.position_direction_ = direction;
    context.position_risk_distance_ = std::numeric_limits<double>::quiet_NaN();
    return context;
  }

  auto with_position_risk_distance(this const BacktestMethodContext& self,
                                   double risk_distance) noexcept
   -> BacktestMethodContext
  {
    auto context = self;
    context.position_risk_distance_ = risk_distance;
    return context;
  }

  auto position_reference_price(this const BacktestMethodContext& self) noexcept
   -> double
  {
    return self.position_reference_price_;
  }

  auto
  position_initial_entry_price(this const BacktestMethodContext& self) noexcept
   -> double
  {
    return self.position_initial_entry_price_;
  }

  auto
  position_latest_entry_price(this const BacktestMethodContext& self) noexcept
   -> double
  {
    return self.position_latest_entry_price_;
  }

  auto position_average_price(this const BacktestMethodContext& self) noexcept
   -> double
  {
    return self.position_average_price_;
  }

  auto position_direction(this const BacktestMethodContext& self) noexcept
   -> double
  {
    return self.position_direction_;
  }

  auto position_risk_distance(this const BacktestMethodContext& self) noexcept
   -> double
  {
    return self.position_risk_distance_;
  }

private:
  auto call_at(this const BacktestMethodContext& self,
               const std::string& tag,
               AssetSnapshot snapshot) noexcept -> const CallRow*
  {
    const auto candle = self.execution_candle_.value_or(snapshot);
    if(!self.call_lookup_ || candle.size() == 0)
      return nullptr;
    const auto it = self.call_lookup_->find(candle.datetime());
    if(it == self.call_lookup_->end())
      return nullptr;
    const auto row = it->second.find(tag);
    return row == it->second.end() ? nullptr : &row->second;
  }

  auto bound_call(this const BacktestMethodContext& self,
                  const std::string& tag) noexcept -> const CallRow*
  {
    if(!self.calls_)
      return nullptr;
    const auto found = std::ranges::find_if(
     *self.calls_, [&tag](const auto* row) { return row->tag == tag; });
    return found == self.calls_->end() ? nullptr : *found;
  }

  static void append_calls(EntryCalls& out, const EntryCalls& rows)
  {
    for(const auto* row : rows) {
      if(std::ranges::find(out, row) == out.end())
        out.push_back(row);
    }
  }

  void remember_call(this const BacktestMethodContext& self, const CallRow* row)
  {
    if(self.signal_calls_ && row &&
       std::ranges::find(*self.signal_calls_, row) == self.signal_calls_->end())
      self.signal_calls_->push_back(row);
  }

  void remember_calls(this const BacktestMethodContext& self,
                      const EntryCalls& rows)
  {
    if(self.signal_calls_)
      append_calls(*self.signal_calls_, rows);
  }

  auto evaluate_condition(this const BacktestMethodContext& self,
                          const auto& method,
                          AssetSnapshot snapshot,
                          bool track_call) -> SignalResult
  {
    auto result = SignalResult{};
    auto context = self;
    context.signal_calls_ = track_call ? &result.calls : nullptr;
    const auto value = evaluate_series_method(method, snapshot, context);
    result.triggered = !std::isnan(value) && value != 0.0;
    return result;
  }

  const StrategyMethodRegistry& series_methods_;
  SeriesEvaluationResults& series_evaluation_results_;
  std::size_t current_index_;
  const BacktestAccountState& account_state_;
  std::size_t pyramiding_layer_;
  const EntryCalls* calls_;
  bool bound_call_fields_;
  const CallValues* call_lookup_ = nullptr;
  EntryCalls* signal_calls_ = nullptr;
  std::optional<AssetSnapshot> execution_candle_;
  std::optional<std::size_t> signal_root_lookback_;
  bool touch_view_{};
  SeriesEvaluationResults* call_cache_;
  const ExternalAssetData* external_data_;
  SeriesEvaluationResults* retrospective_cache_;
  const Market* market_;
  SeriesEvaluationResults* entry_cache_ = nullptr;
  double position_initial_entry_price_{
   std::numeric_limits<double>::quiet_NaN()};
  double position_latest_entry_price_{std::numeric_limits<double>::quiet_NaN()};
  double position_average_price_{std::numeric_limits<double>::quiet_NaN()};
  double position_reference_price_{std::numeric_limits<double>::quiet_NaN()};
  double position_direction_{std::numeric_limits<double>::quiet_NaN()};
  double position_risk_distance_{std::numeric_limits<double>::quiet_NaN()};
};

} // namespace pludux::backtest
