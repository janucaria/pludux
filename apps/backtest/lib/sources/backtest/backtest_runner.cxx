module;

#include <map>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

export module pludux.backtest:backtest_runner;

import pludux;

import :store;
import :execution_model;
import :intrabar_path;
import :asset;
import :external_asset_data;
import :profile;
import :position_sizing;
import :entry_order_sizing;
import :requested_order;
import :requested_order_method_context;
import :trade_entry;
import :trade_exit;
import :take_profit_level;
import :signal_exit_state;
import :stop_loss_level;
import :closed_trade;
import :open_position_snapshot;
import :trade_event;
import :trade_position;
import :trade_session;
import :backtest_timeline;
import :backtest_method_context;
import :entry_filter_method_context;
import :broker;
import :market;
import :system;
import :calls;
import :strategy_intent;
import :strategy_performance;
import :strategy_session;

export namespace pludux::backtest {

class BacktestRunner {
public:
  class PositionRule {
  public:
    struct SignalOrder {
      SignalOrder(StrategyMethod price = OpenMethod{},
                  std::size_t asset_lookback = 1)
      : price{std::move(price)}
      , asset_lookback{asset_lookback}
      {
      }

      auto at_open() const noexcept -> bool
      {
        return series_method_cast<OpenMethod>(price) != nullptr;
      }

      auto at_close() const noexcept -> bool
      {
        return series_method_cast<CloseMethod>(price) != nullptr;
      }

      auto uses_touch() const noexcept -> bool
      {
        return !at_open() && !at_close();
      }

      StrategyMethod price;
      std::size_t asset_lookback;
    };

    class SignalExitRule {
    public:
      SignalExitRule(bool enabled = false,
                     ErasedSeriesMethod<BacktestMethodContext> signal_method =
                      BooleanMethod<false>{},
                     SignalOrder order = {},
                     double reduce = 1.0)
      : enabled_{enabled}
      , signal_method_{std::move(signal_method)}
      , order_{std::move(order)}
      , reduce_{reduce}
      {
      }

      auto enabled(this const SignalExitRule& self) noexcept -> bool
      {
        return self.enabled_;
      }

      auto signal_method(this const SignalExitRule& self) noexcept
       -> const ErasedSeriesMethod<BacktestMethodContext>&
      {
        return self.signal_method_;
      }

      auto order() const noexcept -> const SignalOrder&
      {
        return order_;
      }

      auto reduce(this const SignalExitRule& self) noexcept -> double
      {
        return self.reduce_;
      }

    private:
      bool enabled_;
      ErasedSeriesMethod<BacktestMethodContext> signal_method_;
      SignalOrder order_;
      double reduce_;
    };

    class TakeProfitRule {
    public:
      TakeProfitRule(ErasedSeriesMethod<BacktestMethodContext>
                      price_method = OpenMethod{},
                     bool enabled = false,
                     double reduce = 1.0)
      : price_method_{std::move(price_method)}
      , enabled_{enabled}
      , reduce_{reduce}
      {
      }

      auto price_method(this const TakeProfitRule& self) noexcept
       -> const ErasedSeriesMethod<BacktestMethodContext>&
      {
        return self.price_method_;
      }

      auto enabled(this const TakeProfitRule& self) noexcept -> bool
      {
        return self.enabled_;
      }

      auto reduce(this const TakeProfitRule& self) noexcept -> double
      {
        return self.reduce_;
      }

    private:
      ErasedSeriesMethod<BacktestMethodContext> price_method_;
      bool enabled_;
      double reduce_;
    };

    class StopLossRule {
    public:
      StopLossRule(ErasedSeriesMethod<BacktestMethodContext> price_method =
                    SlRMultipleMethod{1.0},
                   bool enabled = true,
                   bool trailing = false,
                   double reduce = 1.0)
      : price_method_{std::move(price_method)}
      , enabled_{enabled}
      , trailing_{trailing}
      , reduce_{reduce}
      {
      }

      auto price_method(this const StopLossRule& self) noexcept
       -> const ErasedSeriesMethod<BacktestMethodContext>&
      {
        return self.price_method_;
      }

      auto enabled(this const StopLossRule& self) noexcept -> bool
      {
        return self.enabled_;
      }

      auto trailing(this const StopLossRule& self) noexcept -> bool
      {
        return self.trailing_;
      }

      auto reduce(this const StopLossRule& self) noexcept -> double
      {
        return self.reduce_;
      }

    private:
      ErasedSeriesMethod<BacktestMethodContext> price_method_;
      bool enabled_;
      bool trailing_;
      double reduce_;
    };

    PositionRule() = default;

    PositionRule(
     ErasedSeriesMethod<BacktestMethodContext> entry_method,
     std::vector<SignalExitRule> signal_exits,
     ErasedSeriesMethod<BacktestMethodContext> pyramiding_signal,
     std::size_t pyramiding_max_layers,
     std::size_t pyramiding_cooldown,
     ErasedSeriesMethod<BacktestMethodContext> risk_distance_method,
     std::vector<StopLossRule> stop_losses,
     SignalOrder entry_order = {CloseMethod{}, 0},
     SignalOrder pyramiding_order = {},
     StopTargetReferencePrice favorable_stop_target_reference =
      StopTargetReferencePrice::AveragePrice,
     StopTargetReferencePrice unfavorable_stop_target_reference =
      StopTargetReferencePrice::AveragePrice,
     std::vector<TakeProfitRule> take_profits = {},
     ExitActivation signal_exits_activation = ExitActivation::Simultaneous,
     ExitActivation stop_losses_activation = ExitActivation::Simultaneous,
     ExitActivation take_profits_activation = ExitActivation::Simultaneous,
     PyramidingRetrigger pyramiding_retrigger =
      PyramidingRetrigger::EveryEvaluation)
    : entry_method_{std::move(entry_method)}
    , signal_exits_{std::move(signal_exits)}
    , pyramiding_signal_{std::move(pyramiding_signal)}
    , pyramiding_max_layers_{pyramiding_max_layers}
    , pyramiding_cooldown_{pyramiding_cooldown}
    , risk_distance_method_{std::move(risk_distance_method)}
    , stop_losses_{std::move(stop_losses)}
    , entry_order_{std::move(entry_order)}
    , price_exits_start_{!entry_order_.at_close() ? PriceExitsStart::CurrentBar
                                                  : PriceExitsStart::NextBar}
    , pyramiding_order_{std::move(pyramiding_order)}
    , favorable_stop_target_reference_{favorable_stop_target_reference}
    , unfavorable_stop_target_reference_{unfavorable_stop_target_reference}
    , take_profits_{std::move(take_profits)}
    , signal_exits_activation_{signal_exits_activation}
    , stop_losses_activation_{stop_losses_activation}
    , take_profits_activation_{take_profits_activation}
    , pyramiding_retrigger_{pyramiding_retrigger}
    {
    }

    auto entry_method(this const PositionRule& self) noexcept
     -> const ErasedSeriesMethod<BacktestMethodContext>&
    {
      return self.entry_method_;
    }

    auto signal_exits(this const PositionRule& self) noexcept
     -> const std::vector<SignalExitRule>&
    {
      return self.signal_exits_;
    }

    auto pyramiding_signal(this const PositionRule& self) noexcept
     -> const ErasedSeriesMethod<BacktestMethodContext>&
    {
      return self.pyramiding_signal_;
    }

    auto pyramiding_max_layers(this const PositionRule& self) noexcept
     -> std::size_t
    {
      return self.pyramiding_max_layers_;
    }

    auto pyramiding_cooldown(this const PositionRule& self) noexcept
     -> std::size_t
    {
      return self.pyramiding_cooldown_;
    }

    auto risk_distance_method(this const PositionRule& self) noexcept
     -> const ErasedSeriesMethod<BacktestMethodContext>&
    {
      return self.risk_distance_method_;
    }

    auto stop_losses(this const PositionRule& self) noexcept
     -> const std::vector<StopLossRule>&
    {
      return self.stop_losses_;
    }

    void configure_entry(StrategyMethod price,
                         std::size_t asset_lookback,
                         PriceExitsStart start)
    {
      entry_order_ = SignalOrder{std::move(price), asset_lookback};
      price_exits_start_ = start;
    }

    auto entry_order() const noexcept -> const SignalOrder&
    {
      return entry_order_;
    }

    auto price_exits_start() const noexcept -> PriceExitsStart
    {
      return price_exits_start_;
    }

    auto pyramiding_order() const noexcept -> const SignalOrder&
    {
      return pyramiding_order_;
    }

    auto pyramiding_retrigger(this const PositionRule& self) noexcept
     -> PyramidingRetrigger
    {
      return self.pyramiding_retrigger_;
    }

    auto favorable_stop_target_reference(this const PositionRule& self) noexcept
     -> StopTargetReferencePrice
    {
      return self.favorable_stop_target_reference_;
    }

    auto
    unfavorable_stop_target_reference(this const PositionRule& self) noexcept
     -> StopTargetReferencePrice
    {
      return self.unfavorable_stop_target_reference_;
    }

    auto take_profits(this const PositionRule& self) noexcept
     -> const std::vector<TakeProfitRule>&
    {
      return self.take_profits_;
    }

    auto signal_exits_activation(this const PositionRule& self) noexcept
     -> ExitActivation
    {
      return self.signal_exits_activation_;
    }

    auto stop_losses_activation(this const PositionRule& self) noexcept
     -> ExitActivation
    {
      return self.stop_losses_activation_;
    }

    auto take_profits_activation(this const PositionRule& self) noexcept
     -> ExitActivation
    {
      return self.take_profits_activation_;
    }

  private:
    ErasedSeriesMethod<BacktestMethodContext> entry_method_{
     BooleanMethod<false>{}};
    std::vector<SignalExitRule> signal_exits_;
    ErasedSeriesMethod<BacktestMethodContext> pyramiding_signal_{
     BooleanMethod<false>{}};
    std::size_t pyramiding_max_layers_{1};
    std::size_t pyramiding_cooldown_{};
    ErasedSeriesMethod<BacktestMethodContext> risk_distance_method_{
     ValueMethod{1.0}};
    std::vector<StopLossRule> stop_losses_;
    SignalOrder entry_order_{CloseMethod{}, 0};
    PriceExitsStart price_exits_start_{PriceExitsStart::NextBar};
    SignalOrder pyramiding_order_;
    StopTargetReferencePrice favorable_stop_target_reference_{
     StopTargetReferencePrice::AveragePrice};
    StopTargetReferencePrice unfavorable_stop_target_reference_{
     StopTargetReferencePrice::AveragePrice};
    std::vector<TakeProfitRule> take_profits_;
    ExitActivation signal_exits_activation_{ExitActivation::Simultaneous};
    ExitActivation stop_losses_activation_{ExitActivation::Simultaneous};
    ExitActivation take_profits_activation_{ExitActivation::Simultaneous};
    PyramidingRetrigger pyramiding_retrigger_{
     PyramidingRetrigger::EveryEvaluation};
  };

  using EntrySignal = BacktestMethodContext::SignalResult;

  struct SignalTouch {
    double progress;
    double price;
  };

  struct PositionTouches {
    std::optional<std::size_t> trade_id;
    std::vector<std::pair<std::size_t, SignalTouch>> exits;
    std::optional<SignalTouch> pyramid;
  };

  class CompiledStrategy {
  public:
    CompiledStrategy(OrderedNamedRegistry<ErasedSeriesMethod<BacktestMethodContext>>
           series_methods,
          PositionRule long_position,
          PositionRule short_position,
           StrategyPerformanceConfig strategy_performance_config = {},
          ErasedSeriesMethod<EntryFilterMethodContext> entry_filter =
           BooleanMethod<true>{},
          AlternateStrategyActivation alternate_activation =
           AlternateStrategyActivation::Always)
    : strategy_performance{std::move(strategy_performance_config)}
    , entry_filter{std::move(entry_filter)}
    , series_methods{std::move(series_methods)}
    , long_position{std::move(long_position)}
    , short_position{std::move(short_position)}
    , alternate_activation{alternate_activation}
    {
    }

    StrategyPerformance strategy_performance;
    CallValues calls;
    std::string call_table_name;
    bool asset_only_signals{};
    ErasedSeriesMethod<EntryFilterMethodContext> entry_filter;
    OrderedNamedRegistry<ErasedSeriesMethod<BacktestMethodContext>>
     series_methods;
    PositionRule long_position;
    PositionRule short_position;
    AlternateStrategyActivation alternate_activation;
  };

  class RequestedOrderAction {
  public:
    RequestedOrderAction(std::size_t strategy_index,
                         RequestedOrder requested_order,
                         StrategyPerformanceSnapshot strategy_performance,
                         std::size_t evaluation_lookback,
                         PositionSizingDecision sizing_decision,
                         std::size_t sizing_decision_index,
                         std::size_t entry_filter_decision_index,
                         EntryCalls calls = {}) noexcept
    : strategy_index_{strategy_index}
    , requested_order_{std::move(requested_order)}
    , strategy_performance_{std::move(strategy_performance)}
    , evaluation_lookback_{evaluation_lookback}
    , sizing_decision_{std::move(sizing_decision)}
    , sizing_decision_index_{sizing_decision_index}
    , entry_filter_decision_index_{entry_filter_decision_index}
    , calls_{std::move(calls)}
    {
    }

    auto strategy_index(this const RequestedOrderAction& self) noexcept
     -> std::size_t
    {
      return self.strategy_index_;
    }

    auto requested_order(this const RequestedOrderAction& self) noexcept
     -> const RequestedOrder&
    {
      return self.requested_order_;
    }

    auto strategy_performance(this const RequestedOrderAction& self) noexcept
     -> const StrategyPerformanceSnapshot&
    {
      return self.strategy_performance_;
    }

    auto is_long(this const RequestedOrderAction& self) noexcept -> bool
    {
      return self.requested_order_.direction() > 0.0;
    }

    auto pyramiding(this const RequestedOrderAction& self) noexcept -> bool
    {
      return self.requested_order_.pyramiding();
    }

    auto price(this const RequestedOrderAction& self) noexcept -> double
    {
      return self.requested_order_.price();
    }

    auto evaluation_lookback(this const RequestedOrderAction& self) noexcept
     -> std::size_t
    {
      return self.evaluation_lookback_;
    }

    auto sizing_decision_index(this const RequestedOrderAction& self) noexcept
     -> std::size_t
    {
      return self.sizing_decision_index_;
    }

    auto sizing_decision(this const RequestedOrderAction& self) noexcept
     -> const PositionSizingDecision&
    {
      return self.sizing_decision_;
    }

    auto
    entry_filter_decision_index(this const RequestedOrderAction& self) noexcept
     -> std::size_t
    {
      return self.entry_filter_decision_index_;
    }

    auto calls() const noexcept -> const EntryCalls&
    {
      return calls_;
    }

  private:
    std::size_t strategy_index_;
    RequestedOrder requested_order_;
    StrategyPerformanceSnapshot strategy_performance_;
    std::size_t evaluation_lookback_;
    PositionSizingDecision sizing_decision_;
    std::size_t sizing_decision_index_;
    std::size_t entry_filter_decision_index_;
    EntryCalls calls_;
  };

  BacktestRunner(const Asset& asset,
                 const Market& market,
                 const Broker& broker,
                 const Profile& profile,
                 OrderedNamedRegistry<ErasedSeriesMethod<BacktestMethodContext>>
                  series_methods,
                 PositionRule long_position,
                 PositionRule short_position,
                 double total_equity = 0.0,
                 std::size_t pyramiding_layers = 0,
                 bool is_failed = false,
                 double peak_equity = NAN,
                 IntrabarPath intrabar_path = IntrabarPath::CandleDirection,
                 StrategyPerformanceConfig strategy_performance_config = {},
                 ErasedSeriesMethod<EntryFilterMethodContext> entry_filter =
                  BooleanMethod<true>{},
                 std::shared_ptr<const ExternalAssetData> external_data = {})
  : asset_{asset}
  , market_{market}
  , broker_{broker}
  , drawdown_adjustment_{profile.drawdown_adjustment()}
  , insufficient_cash_policy_{profile.insufficient_cash_policy()}
  , current_account_state_{total_equity,
                           0.0,
                           std::isnan(peak_equity) ? total_equity : peak_equity,
                           total_equity}
  , max_drawdown_{0.0}
  , sum_of_durations_{}
  , cumulative_investments_{0.0}
  , profit_count_{0}
  , cumulative_profits_{0.0}
  , loss_count_{0}
  , cumulative_losses_{0.0}
  , break_even_count_{0}
  , strategy_trade_session_{}
  , execution_session_{}
  , strategy_session_{}
  , strategy_performance_{std::move(strategy_performance_config)}
  , entry_filter_{std::move(entry_filter)}
  , position_sizing_{profile.position_sizing().make_method()}
  , external_data_{std::move(external_data)}
  , series_methods_{std::move(series_methods)}
  , long_position_{std::move(long_position)}
  , short_position_{std::move(short_position)}
  , pyramiding_layers_{pyramiding_layers}
  , is_failed_{is_failed}
  , intrabar_path_{intrabar_path}
  {
    uses_intrabar_orders_ =
     uses_touch_orders(long_position_) || uses_touch_orders(short_position_);
  }

  BacktestRunner(const Asset& asset,
                 const Market& market,
                 const Broker& broker,
                 const Profile& profile,
                 std::vector<CompiledStrategy> strategies,
                 double total_equity = 0.0,
                 bool is_failed = false,
                 double peak_equity = NAN,
                 std::shared_ptr<const ExternalAssetData> external_data = {})
  : asset_{asset}
  , market_{market}
  , broker_{broker}
  , drawdown_adjustment_{profile.drawdown_adjustment()}
  , insufficient_cash_policy_{profile.insufficient_cash_policy()}
  , current_account_state_{total_equity,
                           0.0,
                           std::isnan(peak_equity) ? total_equity : peak_equity,
                           total_equity}
  , max_drawdown_{0.0}
  , sum_of_durations_{}
  , cumulative_investments_{0.0}
  , profit_count_{0}
  , cumulative_profits_{0.0}
  , loss_count_{0}
  , cumulative_losses_{0.0}
  , break_even_count_{0}
  , position_sizing_{profile.position_sizing().make_method()}
  , external_data_{std::move(external_data)}
  , is_failed_{is_failed}
  {
    if(strategies.empty()) {
      throw std::invalid_argument{"BacktestRunner requires a main strategy"};
    }
    strategy_states_.reserve(strategies.size());
    for(auto& strategy : strategies) {
      uses_intrabar_orders_ = uses_intrabar_orders_ ||
                              uses_touch_orders(strategy.long_position) ||
                              uses_touch_orders(strategy.short_position);
      needs_open_market_ = needs_open_market_ ||
                           has_open_orders(strategy.long_position) ||
                           has_open_orders(strategy.short_position);
      strategy_states_.emplace_back(std::move(strategy));
    }
    if(strategy_states_.front().alternate_activation !=
        AlternateStrategyActivation::Always) {
      throw std::invalid_argument{"Main strategy must always be active"};
    }
    activate_strategy(0);
  }

  bool needs_open_market() const noexcept
  {
    return needs_open_market_ || has_open_orders(long_position_) ||
           has_open_orders(short_position_);
  }

  auto strategy_count(this const BacktestRunner& self) noexcept -> std::size_t
  {
    return self.strategy_states_.empty() ? 1 : self.strategy_states_.size();
  }

  auto is_failed(this const BacktestRunner& self) noexcept -> bool
  {
    return self.is_failed_;
  }

  void is_failed(this BacktestRunner& self, bool is_failed) noexcept
  {
    self.is_failed_ = is_failed;
  }

  auto asset(this const BacktestRunner& self) noexcept -> const Asset&
  {
    return self.asset_;
  }

  void portfolio_account(this BacktestRunner& self,
                         BacktestAccountState account,
                         double reserved_notional) noexcept
  {
    self.other_backtests_unrealized_pnl_ =
     account.unrealized_pnl() - self.execution_session_.unrealized_pnl();
    self.current_account_state_ = account;
    self.other_backtests_reserved_notional_ =
     std::max(reserved_notional - self.reserved_notional(), 0.0);
  }

  auto account_state(this const BacktestRunner& self) noexcept
   -> const BacktestAccountState&
  {
    return self.current_account_state_;
  }

  auto current_bar_event_count(this const BacktestRunner& self) noexcept
   -> std::size_t
  {
    return self.execution_session_.trade_events().size();
  }

  auto unrealized_pnl(this const BacktestRunner& self) noexcept -> double
  {
    return self.execution_session_.unrealized_pnl();
  }

  auto reserved_notional(this const BacktestRunner& self) noexcept -> double
  {
    return std::abs(self.execution_session_.unrealized_investment());
  }

  auto net_exposure(this const BacktestRunner& self) noexcept -> double
  {
    const auto& position = self.execution_session_.open_position();
    if(!position) {
      return 0.0;
    }
    return position->position_size() * self.execution_session_.market_price();
  }

  auto has_open_position(this const BacktestRunner& self) noexcept -> bool
  {
    return self.execution_session_.is_open();
  }

  auto executed_layer_count(this const BacktestRunner& self) noexcept
   -> std::size_t
  {
    return self.executed_layer_count_;
  }

  void portfolio_open_trade_capacity_available(this BacktestRunner& self,
                                               bool value) noexcept
  {
    self.portfolio_open_trade_capacity_available_ = value;
  }

  void portfolio_combined_layer_capacity_available(this BacktestRunner& self,
                                                   bool value) noexcept
  {
    self.portfolio_combined_layer_capacity_available_ = value;
  }

  void run(this BacktestRunner& self,
           SeriesEvaluationResults& series_evaluation_results,
           BacktestTimeline& timeline)
  {
    const auto mark_at_open =
     self.needs_open_market() || self.uses_intrabar_orders();
    if(!self.begin_bar(timeline, mark_at_open)) {
      return;
    }
    self.run_open_exits();
    if(mark_at_open)
      self.update_accounting();
    self.prepare_entry_candidates(series_evaluation_results,
                                  self.intrabar_path_);
    if(self.uses_intrabar_orders()) {
      self.prepare_position_candidates(
       series_evaluation_results, self.intrabar_path_, 0.0);
    }
    self.run_touch_exits(0.0,
                         self.active_snapshot_->open(),
                         self.intrabar_path_,
                         std::span{&series_evaluation_results, 1},
                         true);
    self.settle_portfolio_account();
    self.run_open_entries(series_evaluation_results);
    self.run_signal_path(
     std::span{&series_evaluation_results, 1},
     [&](double progress) {
       self.prepare_position_candidates(
        series_evaluation_results, self.intrabar_path_, progress);
     },
     [&](double progress, bool initial_allowed) {
       self.run_touch_entries(
        series_evaluation_results, progress, initial_allowed);
     });
    if(mark_at_open) {
      self.mark_bar_close();
      self.update_accounting();
    }
    self.run_close_exits(series_evaluation_results);
    self.run_close_entries(series_evaluation_results);
    self.finish_bar(series_evaluation_results, timeline);
  }

  void run(this BacktestRunner& self,
           std::vector<SeriesEvaluationResults>& setup_series_results,
           BacktestTimeline& timeline)
  {
    const auto mark_at_open =
     self.needs_open_market() || self.uses_intrabar_orders();
    if(!self.begin_bar(timeline, mark_at_open)) {
      return;
    }
    self.run_open_exits();
    if(mark_at_open)
      self.update_accounting();
    self.prepare_signal_candidates(setup_series_results, self.intrabar_path_);
    self.run_touch_exits(0.0,
                         self.active_snapshot_->open(),
                         self.intrabar_path_,
                         setup_series_results,
                         true);
    self.settle_portfolio_account();
    self.run_open_entries(setup_series_results);
    self.run_signal_path(
     setup_series_results,
     [&](double progress) {
       self.prepare_position_candidates(
        setup_series_results, self.intrabar_path_, progress);
     },
     [&](double progress, bool initial_allowed) {
       if(const auto action = self.discover_touch_requested_order(
           setup_series_results, progress, initial_allowed)) {
         self.execute_requested_order(*action, setup_series_results);
       }
     });
    if(mark_at_open) {
      self.mark_bar_close();
      self.update_accounting();
    }
    self.run_close_exits(setup_series_results);
    self.run_close_entries(setup_series_results);
    self.finish_bar(setup_series_results, timeline);
  }

  auto begin_bar(this BacktestRunner& self,
                 const BacktestTimeline& timeline,
                 bool mark_at_open = false) -> bool
  {
    if(self.is_failed() || self.active_snapshot_ ||
       timeline.size() >= self.asset_.size()) {
      return false;
    }
    self.active_timeline_index_ = timeline.size();
    self.active_snapshot_.emplace(
     self.asset_.get_snapshot(self.active_timeline_index_));
    self.entry_touches_.assign(self.strategy_count(), {});
    self.position_touches_.assign(self.strategy_count(), {});
    const auto& asset_snapshot = *self.active_snapshot_;
    const auto market_timestamp =
     static_cast<std::time_t>(asset_snapshot.datetime());
    const auto mark_price =
     mark_at_open ? asset_snapshot.open() : asset_snapshot.close();
    self.active_market_price_ = mark_price;
    const auto execution_mark = self.watchlist_exit_required_ &&
                                 !usable_trade_price(mark_price)
                                ? self.last_execution_mark_
                                : mark_price;
    if(usable_trade_price(execution_mark)) {
      self.last_execution_mark_ = execution_mark;
    }
    self.execution_session_.begin_market_bar(
     market_timestamp, execution_mark, asset_snapshot.lookback());
    for(auto index = std::size_t{}; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.strategy_trade_session_.begin_market_bar(
       market_timestamp, mark_price, asset_snapshot.lookback());
      self.strategy_session_.begin_market_bar(market_timestamp, mark_price);
      self.closed_position_is_long_.reset();
    }
    self.entry_filter_decisions_.clear();
    self.position_sizing_decisions_.clear();
    self.settled_realized_exit_count_ = 0;
    self.settled_closed_trade_count_ = 0;

    self.current_account_state_.unrealized_pnl(
     self.other_backtests_unrealized_pnl_ +
     self.execution_session_.unrealized_pnl());
    return true;
  }

  void mark_bar_close(this BacktestRunner& self)
  {
    const auto close = self.active_snapshot_->close();
    self.mark_bar_price(close);
    if(self.watchlist_exit_required_ && usable_trade_price(close)) {
      self.execution_session_.market_price(close);
      self.last_execution_mark_ = close;
    }
  }

  auto current_market_price(this const BacktestRunner& self) noexcept -> double
  {
    return self.active_market_price_;
  }

  void mark_bar_price(this BacktestRunner& self, double price)
  {
    self.active_market_price_ = price;
    if(!self.watchlist_exit_required_) {
      self.execution_session_.market_price(price);
      if(usable_trade_price(price)) {
        self.last_execution_mark_ = price;
      }
    }
    for(std::size_t index = 0; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.strategy_trade_session_.market_price(price);
      self.strategy_session_.market_price(price);
    }
  }

  void watchlist_member(this BacktestRunner& self, bool value) noexcept
  {
    self.watchlist_member_ = value;
  }

  void require_watchlist_exit(this BacktestRunner& self) noexcept
  {
    if(self.execution_session_.is_open()) {
      self.watchlist_exit_required_ = true;
    }
  }

  auto watchlist_exit_required(this const BacktestRunner& self) noexcept -> bool
  {
    return self.watchlist_exit_required_;
  }

  void run_watchlist_exit(this BacktestRunner& self, bool at_close)
  {
    if(!self.watchlist_exit_required_) {
      return;
    }
    const auto open = self.active_snapshot_->open();
    const auto price = at_close ? self.active_snapshot_->close() : open;
    if(!usable_trade_price(price) || (at_close && usable_trade_price(open))) {
      return;
    }
    auto exit = self.make_exit_trade(
     self.execution_session_.open_position()->position_size(),
     price,
     TradeExit::Reason::watchlist_removal,
     1.0);
    if(!exit) {
      return;
    }
    self.activate_strategy(self.execution_owner_strategy_index_.value_or(0));
    self.execution_session_.exit_position(*exit,
                                          self.broker_.calculate_fee(*exit));
    self.execution_strategy_trade_id_.reset();
    self.execution_owner_strategy_index_.reset();
    self.campaign_unit_quantity_.reset();
    self.executed_layer_count_ = 0;
    self.watchlist_exit_required_ = false;
  }

  void run_open_exits(this BacktestRunner& self)
  {
    const auto open = self.active_snapshot_->open();
    for(auto index = std::size_t{}; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.process_open_price(open, self.closed_position_is_long_);
    }
  }

  void run_open_entries(this BacktestRunner& self,
                        SeriesEvaluationResults& series_evaluation_results)
  {
    const auto asset_snapshot = *self.active_snapshot_;
    auto context = self.make_context(series_evaluation_results);
    const auto decision_snapshot = self.active_timeline_index_ > 0 ||
                                     self.needs_open_market() ||
                                     self.uses_intrabar_orders()
                                    ? asset_snapshot[1]
                                    : asset_snapshot;
    const auto current_drawdown_ratio =
     self.current_account_state_.drawdown_ratio();
    if(const auto& position = self.strategy_trade_session_.open_position()) {
      const auto& rule = position->is_long_direction() ? self.long_position_
                                                       : self.short_position_;
      const auto position_context =
       self.with_open_position_context(context, *position);
      if(rule.pyramiding_order().at_open() && !self.pyramiding_is_paused() &&
         self.pyramiding_signal_triggered(
          rule, asset_snapshot, position_context, true)) {
        self.execute_pyramiding_action(
         asset_snapshot.open(), decision_snapshot, context);
      } else {
        self.run_touch_pyramid(0.0, decision_snapshot, context);
      }
    }

    if(self.strategy_trade_session_.is_flat()) {
      const auto pending_entries =
       std::array{self.entry_signal_at(
                   self.long_position_, 0, 0.0, asset_snapshot, context),
                  self.entry_signal_at(
                   self.short_position_, 1, 0.0, asset_snapshot, context)};
      self.execute_pending_entry(asset_snapshot.open(),
                                 pending_entries,
                                 decision_snapshot,
                                 context,
                                 current_drawdown_ratio,
                                 self.closed_position_is_long_);
    }
  }

  void
  run_open_entries(this BacktestRunner& self,
                   std::vector<SeriesEvaluationResults>& setup_series_results)
  {
    if(auto requested_order =
        self.discover_open_requested_order(setup_series_results)) {
      self.execute_requested_order(*requested_order, setup_series_results);
    }
  }

  auto discover_open_requested_order(
   this BacktestRunner& self,
   std::vector<SeriesEvaluationResults>& setup_series_results)
   -> std::optional<RequestedOrderAction>
  {
    self.validate_setup_result_count(setup_series_results);
    self.entry_admission_open_ = self.execution_session_.is_flat();
    self.entry_discovery_mode_ = true;
    self.discovered_requested_order_.reset();
    for(auto index = std::size_t{}; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.run_open_entries(setup_series_results[index]);
    }
    self.entry_discovery_mode_ = false;
    return std::exchange(self.discovered_requested_order_, std::nullopt);
  }

  void run_intrabar(this BacktestRunner& self)
  {
    self.run_intrabar(self.intrabar_path_);
  }

  void run_intrabar(this BacktestRunner& self, IntrabarPath path)
  {
    const auto prices = self.intrabar_prices(path);
    for(auto setup = std::size_t{}; setup < self.strategy_count(); ++setup) {
      self.activate_strategy(setup);
      for(auto index = std::size_t{1}; index < prices.size(); ++index) {
        self.process_price_segment(
         prices[index - 1], prices[index], self.closed_position_is_long_);
      }
    }
  }

  auto intrabar_prices(this const BacktestRunner& self,
                       IntrabarPath path) noexcept -> IntrabarPrices
  {
    const auto bar = *self.active_snapshot_;
    return make_intrabar_prices(
     path, bar.open(), bar.high(), bar.low(), bar.close());
  }

  auto price_at_progress(this const BacktestRunner& self,
                         IntrabarPath path,
                         double progress) noexcept -> double
  {
    const auto prices = self.intrabar_prices(path);
    if(progress == 3.0) {
      return prices.back();
    }
    for(const auto& setup : self.entry_touches_) {
      for(const auto& touch : setup) {
        if(touch && touch->progress == progress) {
          return touch->price;
        }
      }
    }
    for(const auto& setup : self.position_touches_) {
      if(setup.pyramid && setup.pyramid->progress == progress) {
        return setup.pyramid->price;
      }
      for(const auto& [index, touch] : setup.exits) {
        if(touch.progress == progress) {
          return touch.price;
        }
      }
    }
    const auto leg = static_cast<std::size_t>(progress);
    return std::lerp(
     prices[leg], prices[leg + 1], progress - static_cast<double>(leg));
  }

  auto next_signal_checkpoint(this const BacktestRunner& self,
                              double previous,
                              double next) noexcept -> double
  {
    const auto consider = [&](const SignalTouch& touch) {
      if(touch.progress > previous && touch.progress < next) {
        next = touch.progress;
      }
    };
    for(const auto& setup : self.entry_touches_) {
      for(const auto& touch : setup) {
        if(touch)
          consider(*touch);
      }
    }
    for(const auto& setup : self.position_touches_) {
      if(setup.pyramid)
        consider(*setup.pyramid);
      for(const auto& [index, touch] : setup.exits) {
        consider(touch);
      }
    }
    return next;
  }

  void run_intrabar_segment(this BacktestRunner& self, double start, double end)
  {
    for(std::size_t setup = 0; setup < self.strategy_count(); ++setup) {
      self.activate_strategy(setup);
      self.process_price_segment(start, end, self.closed_position_is_long_);
    }
  }

  auto uses_intrabar_orders(this const BacktestRunner& self) noexcept -> bool
  {
    return self.uses_intrabar_orders_;
  }

  void prepare_signal_candidates(
   this BacktestRunner& self,
   std::vector<SeriesEvaluationResults>& setup_series_results,
   IntrabarPath path)
  {
    if(!self.uses_intrabar_orders()) {
      return;
    }
    self.validate_setup_result_count(setup_series_results);
    for(std::size_t index = 0; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.prepare_entry_candidates(setup_series_results[index], path);
      self.prepare_position_candidates(setup_series_results[index], path, 0.0);
    }
  }

  void
  prepare_position_candidates(this BacktestRunner& self,
                              std::vector<SeriesEvaluationResults>& results,
                              IntrabarPath path,
                              double progress)
  {
    for(std::size_t index = 0; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.prepare_position_candidates(results[index], path, progress);
    }
  }

  void run_touch_exits(this BacktestRunner& self,
                       double progress,
                       double price,
                       IntrabarPath path,
                       std::span<SeriesEvaluationResults> results,
                       bool include_open = false)
  {
    for(std::size_t index = 0; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      auto& touches = self.position_touches_[index];
      if(!self.strategy_trade_session_.open_position()) {
        continue;
      }
      const auto& position = *self.strategy_trade_session_.open_position();
      auto fills = std::vector<std::pair<std::size_t, std::optional<double>>>{};
      if(include_open) {
        for(const auto exit :
            self.open_signal_exit_indices(position, results[index])) {
          fills.emplace_back(exit, std::nullopt);
        }
      }
      if(touches.trade_id == position.trade_id()) {
        std::erase_if(touches.exits, [&](const auto& exit) {
          if(exit.second.progress != progress) {
            return false;
          }
          fills.emplace_back(exit.first, exit.second.price);
          return true;
        });
      }
      std::ranges::sort(fills, {}, [](const auto& fill) { return fill.first; });
      const auto& rule = position.is_long_direction() ? self.long_position_
                                                      : self.short_position_;
      for(const auto& [exit, touch_price] : fills) {
        const auto& open = self.strategy_trade_session_.open_position();
        if(!open) {
          break;
        }
        if(touch_price && open->signal_exit_states()[exit].active() &&
           !self.signal_exit_is_eligible(*open, rule, exit)) {
          if(const auto later = first_touch(self.intrabar_prices(path),
                                            *touch_price,
                                            progress,
                                            *touch_price,
                                            false)) {
            touches.exits.emplace_back(exit, *later);
          }
          continue;
        }
        if(touch_price) {
          const auto& rule_exit = rule.signal_exits()[exit];
          auto context = self.with_open_position_context(
           self.make_context(results[index]), *open);
          context.use_touch_view();
          if(!self.evaluate_rule_signal(rule_exit.signal_method(),
                                        rule_exit.order(),
                                        *self.active_snapshot_,
                                        context))
            continue;
        }
        self.execute_signal_exit(
         exit, touch_price.value_or(price), self.closed_position_is_long_);
      }
    }
  }

  auto discover_touch_requested_order(
   this BacktestRunner& self,
   std::vector<SeriesEvaluationResults>& setup_series_results,
   double progress,
   bool initial_allowed = true) -> std::optional<RequestedOrderAction>
  {
    self.validate_setup_result_count(setup_series_results);
    self.entry_admission_open_ = self.execution_session_.is_flat();
    self.entry_discovery_mode_ = true;
    self.discovered_requested_order_.reset();
    for(std::size_t index = 0; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.run_touch_entries(
       setup_series_results[index], progress, initial_allowed);
    }
    self.entry_discovery_mode_ = false;
    return std::exchange(self.discovered_requested_order_, std::nullopt);
  }

  void run_close_exits(this BacktestRunner& self,
                       SeriesEvaluationResults& series_evaluation_results)
  {
    const auto asset_snapshot = *self.active_snapshot_;
    auto context = self.make_context(series_evaluation_results);
    self.execute_signal_exits(asset_snapshot.close(),
                              asset_snapshot,
                              context,
                              self.closed_position_is_long_);
  }

  void
  run_close_exits(this BacktestRunner& self,
                  std::vector<SeriesEvaluationResults>& setup_series_results)
  {
    if(setup_series_results.size() != self.strategy_count()) {
      throw std::invalid_argument{"Backtest strategy result count mismatch"};
    }
    for(auto index = std::size_t{}; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.run_close_exits(setup_series_results[index]);
    }
  }

  void run_close_entries(this BacktestRunner& self,
                         SeriesEvaluationResults& series_evaluation_results)
  {
    const auto asset_snapshot = *self.active_snapshot_;
    auto context = self.make_context(series_evaluation_results);
    const auto current_drawdown_ratio =
     self.current_account_state_.drawdown_ratio();
    if(self.strategy_trade_session_.is_open()) {
      const auto& position = *self.strategy_trade_session_.open_position();
      const auto& rule = position.is_long_direction() ? self.long_position_
                                                      : self.short_position_;
      const auto position_context =
       self.with_open_position_context(context, position);
      const auto& order = rule.pyramiding_order();
      if(order.at_close() && !self.pyramiding_is_paused() &&
         self.pyramiding_signal_triggered(
          rule, asset_snapshot, position_context)) {
        self.execute_pyramiding_action(
         asset_snapshot.close(), asset_snapshot, context);
      } else {
        self.run_touch_pyramid(3.0, asset_snapshot, context);
      }
    }

    if(self.strategy_trade_session_.is_flat()) {
      self.execute_current_close_entry(asset_snapshot.close(),
                                       asset_snapshot,
                                       context,
                                       current_drawdown_ratio,
                                       self.closed_position_is_long_);
    }
  }

  void
  run_close_entries(this BacktestRunner& self,
                    std::vector<SeriesEvaluationResults>& setup_series_results)
  {
    if(auto requested_order =
        self.discover_close_requested_order(setup_series_results)) {
      self.execute_requested_order(*requested_order, setup_series_results);
    }
  }

  auto discover_close_requested_order(
   this BacktestRunner& self,
   std::vector<SeriesEvaluationResults>& setup_series_results)
   -> std::optional<RequestedOrderAction>
  {
    self.validate_setup_result_count(setup_series_results);
    self.entry_admission_open_ = self.execution_session_.is_flat();
    self.entry_discovery_mode_ = true;
    self.discovered_requested_order_.reset();
    for(auto index = std::size_t{}; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      self.run_close_entries(setup_series_results[index]);
    }
    self.entry_discovery_mode_ = false;
    return std::exchange(self.discovered_requested_order_, std::nullopt);
  }

  void execute_requested_order(
   this BacktestRunner& self,
   const RequestedOrderAction& action,
   std::vector<SeriesEvaluationResults>& setup_series_results)
  {
    self.validate_setup_result_count(setup_series_results);
    self.activate_strategy(action.strategy_index());
    auto context =
      self.make_context(setup_series_results[action.strategy_index()]);
    const auto evaluation_snapshot =
     self.requested_order_evaluation_snapshot(action);
    self.requested_order_preapproved_ = &action.requested_order();
    self.requested_order_decision_preapproved_ = &action.sizing_decision();
    self.entry_admission_open_ = true;
    if(action.pyramiding()) {
      self.execute_pyramiding_action(
       action.price(), evaluation_snapshot, context);
    } else {
      self.execute_entry_action(action.is_long(),
                                action.price(),
                                evaluation_snapshot,
                                context,
                                self.current_account_state_.drawdown_ratio(),
                                action.calls());
    }
    self.requested_order_preapproved_ = nullptr;
    self.requested_order_decision_preapproved_ = nullptr;
    if(action.sizing_decision_index() + 1 <
       self.position_sizing_decisions_.size()) {
      std::rotate(self.position_sizing_decisions_.begin() +
                   static_cast<std::ptrdiff_t>(action.sizing_decision_index()),
                  self.position_sizing_decisions_.end() - 1,
                  self.position_sizing_decisions_.end());
    }
    if(action.entry_filter_decision_index() + 1 <
       self.entry_filter_decisions_.size()) {
      std::rotate(
       self.entry_filter_decisions_.begin() +
        static_cast<std::ptrdiff_t>(action.entry_filter_decision_index()),
       self.entry_filter_decisions_.end() - 1,
       self.entry_filter_decisions_.end());
    }
  }

  auto evaluate_requested_order(
   this const BacktestRunner& self,
   const RequestedOrderAction& action,
   const ComparatorMethod& method) noexcept
   -> double
  {
    return evaluate_series_method(
     method,
     self.requested_order_evaluation_snapshot(action),
     RequestedOrderMethodContext{action.requested_order(),
                                 action.strategy_performance()});
  }

  void settle_portfolio_account(this BacktestRunner& self) noexcept
  {
    self.update_accounting();
  }

  void finish_bar(this BacktestRunner& self,
                  SeriesEvaluationResults& series_evaluation_results,
                  BacktestTimeline& timeline)
  {
    self.current_strategy_timeline_states_.resize(self.strategy_count());
    const auto asset_snapshot = *self.active_snapshot_;
    auto context = self.make_context(series_evaluation_results);

    self.current_strategy_timeline_states_[0] =
       StrategyTimelineState{self.strategy_session_.intents(),
                                 self.strategy_session_.closed_positions(),
                                 self.strategy_session_.position(),
                                 self.strategy_performance_.snapshot(),
                                self.active_entry_filtered_position()};

    self.update_accounting();

    timeline.append(BacktestTimeline::Row{
     .market_timestamp = self.active_snapshot_->datetime(),
     .market_price = self.execution_session_.market_price(),
     .market_lookback = self.execution_session_.market_lookback(),
     .trade_events = self.execution_session_.trade_events(),
     .closed_trades = self.execution_session_.closed_trades(),
     .open_position = self.execution_session_.open_position_snapshot(),
     .entry_filter_decisions = self.entry_filter_decisions_,
     .position_sizing_decisions = self.position_sizing_decisions_,
     .strategy_states = self.current_strategy_timeline_states_,
     .capital = self.current_account_state_.capital(),
     .equity = self.current_account_state_.equity(),
     .peak_equity = self.current_account_state_.peak_equity(),
     .drawdown = self.current_account_state_.drawdown(),
     .max_drawdown = self.max_drawdown_,
     .cumulative_duration = self.sum_of_durations_,
     .cumulative_investment = self.cumulative_investments_,
     .profit_count = self.profit_count_,
     .cumulative_profit = self.cumulative_profits_,
     .loss_count = self.loss_count_,
     .cumulative_loss = self.cumulative_losses_,
     .break_even_count = self.break_even_count_,
     .open_trade_count = self.execution_session_.is_open() ? 1U : 0U,
     .unrealized_pnl = self.execution_session_.unrealized_pnl(),
     .unrealized_investment = self.execution_session_.unrealized_investment(),
     .unrealized_duration = self.execution_session_.unrealized_duration()});

    self.store_named_series(asset_snapshot, context, series_evaluation_results);
    self.active_snapshot_.reset();
    self.current_strategy_timeline_states_.clear();
  }

  void finish_bar(this BacktestRunner& self,
                  std::vector<SeriesEvaluationResults>& setup_series_results,
                  BacktestTimeline& timeline)
  {
    if(setup_series_results.size() != self.strategy_count()) {
      throw std::invalid_argument{"Backtest strategy result count mismatch"};
    }
    const auto asset_snapshot = *self.active_snapshot_;
    self.current_strategy_timeline_states_.resize(self.strategy_count());
    for(auto index = std::size_t{1}; index < self.strategy_count(); ++index) {
      self.activate_strategy(index);
      auto context = self.make_context(setup_series_results[index]);
      self.store_named_series(
       asset_snapshot, context, setup_series_results[index]);
      self.current_strategy_timeline_states_[index] =
         StrategyTimelineState{self.strategy_session_.intents(),
                                   self.strategy_session_.closed_positions(),
                                   self.strategy_session_.position(),
                                   self.strategy_performance_.snapshot(),
                                  self.active_entry_filtered_position()};
    }
    self.activate_strategy(0);
    self.finish_bar(setup_series_results[0], timeline);
  }

private:
  static bool is_custom_entry(const PositionRule& rule) noexcept
  {
    return rule.entry_order().uses_touch();
  }

  static auto uses_touch_orders(const PositionRule& rule) noexcept -> bool
  {
    return is_custom_entry(rule) ||
           (rule.pyramiding_max_layers() > 1 &&
            rule.pyramiding_order().uses_touch()) ||
           std::ranges::any_of(rule.signal_exits(), [](const auto& exit) {
             return exit.enabled() && exit.order().uses_touch();
           });
  }

  static bool has_open_orders(const PositionRule& rule) noexcept
  {
    return (rule.entry_order().at_open() &&
            !series_method_cast<BooleanMethod<false>>(rule.entry_method())) ||
           (rule.pyramiding_max_layers() > 1 &&
            rule.pyramiding_order().at_open()) ||
           std::ranges::any_of(rule.signal_exits(), [](const auto& exit) {
             return exit.enabled() && exit.order().at_open();
           });
  }

  static auto signal_market_view(const AssetSnapshot& candle,
                                 const PositionRule::SignalOrder& order,
                                 bool at_open) noexcept -> AssetSnapshot
  {
    if(at_open && order.asset_lookback == 0)
      return candle.at_open();
    return candle[order.asset_lookback];
  }

  auto signal_cache(this BacktestRunner& self,
                    const AssetSnapshot& market,
                    SeriesEvaluationResults& scratch)
   -> SeriesEvaluationResults&
  {
    if(!market.open_only() && self.active_strategy_index_) {
      auto& state = self.strategy_states_[*self.active_strategy_index_];
      if(state.asset_only_signals)
        return state.asset_signal_cache;
    }
    return scratch;
  }

  auto evaluate_rule_signal(this BacktestRunner& self,
                            const StrategyMethod& method,
                            const PositionRule::SignalOrder& order,
                            const AssetSnapshot& candle,
                            BacktestMethodContext context,
                            bool at_open = false) -> bool
  {
    auto scratch = SeriesEvaluationResults{};
    const auto market = signal_market_view(candle, order, at_open);
    context.use_signal_view(market, self.signal_cache(market, scratch));
    return evaluate_signal_method(method, market, context);
  }

  auto evaluate_entry_signal(this BacktestRunner& self,
                             const PositionRule& rule,
                             const AssetSnapshot& candle,
                             BacktestMethodContext context,
                             bool at_open = false) -> EntrySignal
  {
    auto scratch = SeriesEvaluationResults{};
    const auto market = signal_market_view(candle, rule.entry_order(), at_open);
    auto& cache = self.signal_cache(market, scratch);
    context.use_entry_fields(cache);
    context.use_signal_view(market, cache);
    return context.entry_signal(rule.entry_method(), market);
  }

  auto has_touch(this const BacktestRunner& self,
                 std::size_t side,
                 double progress) noexcept -> bool
  {
    const auto& touch =
     self.entry_touches_[self.active_strategy_index_.value_or(0)][side];
    return touch && touch->progress == progress;
  }

  auto entry_signal_at(this BacktestRunner& self,
                       const PositionRule& rule,
                       std::size_t side,
                       double progress,
                       const AssetSnapshot& candle,
                       BacktestMethodContext context) -> EntrySignal
  {
    if(self.has_touch(side, progress)) {
      context.use_touch_view();
      return self.evaluate_entry_signal(rule, candle, context);
    }
    const auto at_open = progress == 0.0;
    const auto& order = rule.entry_order();
    if(!(at_open ? order.at_open() : order.at_close()))
      return {};
    return self.evaluate_entry_signal(rule, candle, context, at_open);
  }

  static auto usable_trade_price(double price) noexcept -> bool
  {
    return std::isfinite(price) && price > 0.0;
  }

  static auto first_touch(const IntrabarPrices& prices,
                          double price,
                          double start_progress,
                          double start_price,
                          bool include_start = true) noexcept
   -> std::optional<SignalTouch>
  {
    if(!usable_trade_price(price)) {
      return std::nullopt;
    }
    if(include_start && start_price == price) {
      return SignalTouch{start_progress, price};
    }
    for(auto leg = static_cast<std::size_t>(start_progress);
        leg + 1 < prices.size();
        ++leg) {
      const auto end = prices[leg + 1];
      const auto [low, high] = std::minmax(start_price, end);
      if(start_price != end && low <= price && price <= high) {
        const auto progress =
         static_cast<double>(leg) + (price - prices[leg]) / (end - prices[leg]);
        if(include_start || progress > start_progress) {
          return SignalTouch{std::max(start_progress, progress), price};
        }
      }
      start_price = end;
    }
    return std::nullopt;
  }

  void prepare_entry_candidates(this BacktestRunner& self,
                                SeriesEvaluationResults& committed_results,
                                IntrabarPath path)
  {
    if(!self.uses_intrabar_orders()) {
      return;
    }
    const auto candle = *self.active_snapshot_;
    const auto prices = self.intrabar_prices(path);
    const auto account = self.current_account_state_;
    auto context = BacktestMethodContext{self.series_methods_,
                                         committed_results,
                                         candle.index(),
                                         account,
                                         self.pyramiding_layers_,
                                         self.position_calls(),
                                         nullptr,
                                         self.external_data_.get(),
                                         &self.retrospective_cache_};
    auto& touches =
     self.entry_touches_[self.active_strategy_index_.value_or(0)];
    context.use_call_table(self.call_values());
    context.use_execution_candle(candle);
    const auto prepare = [&](std::size_t side, const PositionRule& rule) {
      if(!is_custom_entry(rule))
        return;
      auto price_context = context;
      auto cache = SeriesEvaluationResults{};
      if(self.call_values())
        price_context.use_entry_fields(cache);
      const auto price =
       evaluate_series_method(rule.entry_order().price, candle, price_context);
      if(price > 0.0 && candle.low() <= price && price <= candle.high())
        touches[side] = first_touch(prices, price, 0.0, prices.front());
    };
    prepare(0, self.long_position_);
    prepare(1, self.short_position_);
  }

  void prepare_position_candidates(this BacktestRunner& self,
                                   SeriesEvaluationResults& results,
                                   IntrabarPath path,
                                   double progress)
  {
    auto& touches =
     self.position_touches_[self.active_strategy_index_.value_or(0)];
    const auto& position = self.strategy_trade_session_.open_position();
    if(!position) {
      touches = {};
      return;
    }
    if(touches.trade_id == position->trade_id()) {
      return;
    }
    // A new position's own signals can only act on the path from its fill.
    touches = {};
    touches.trade_id = position->trade_id();
    const auto& rule =
     position->is_long_direction() ? self.long_position_ : self.short_position_;
    const auto candle = *self.active_snapshot_;
    const auto prices = self.intrabar_prices(path);
    const auto start_price = self.current_market_price();
    const auto account = self.current_account_state_;
    auto cache = SeriesEvaluationResults{};
    auto context = self.with_open_position_context(
     BacktestMethodContext{self.series_methods_,
                           results,
                           candle.index(),
                           account,
                           self.pyramiding_layers_,
                           self.position_calls(),
                           nullptr,
                           self.external_data_.get(),
                           &cache},
     *position);
    context.use_call_table(self.call_values());
    context.use_execution_candle(candle);
    context.bind_calls(self.position_calls(), candle.index());
    const auto locate =
     [&](const PositionRule::SignalOrder& order) -> std::optional<SignalTouch> {
      const auto price = evaluate_series_method(order.price, candle, context);
      return candle.low() <= price && price <= candle.high()
              ? first_touch(prices, price, progress, start_price)
              : std::nullopt;
    };
    for(std::size_t index = 0; index < rule.signal_exits().size(); ++index) {
      const auto& exit = rule.signal_exits()[index];
      const auto& order = exit.order();
      if(exit.enabled() && order.uses_touch() &&
         index < position->signal_exit_states().size() &&
         !position->signal_exit_states()[index].consumed()) {
        if(const auto touch = locate(order)) {
          touches.exits.emplace_back(index, *touch);
        }
      }
    }
    const auto& pyramid = rule.pyramiding_order();
    if(pyramid.uses_touch() && rule.pyramiding_max_layers() > 1 &&
       !self.pyramiding_is_paused()) {
      const auto touch = locate(pyramid);
      if(touch && touch->price > 0.0) {
        touches.pyramid = touch;
      } else if(rule.pyramiding_retrigger() ==
                PyramidingRetrigger::AfterFalse) {
        self.pyramiding_signal_triggered(rule, candle, context);
      }
    }
  }

  void run_touch_pyramid(this BacktestRunner& self,
                         double progress,
                         const AssetSnapshot& evaluation,
                         BacktestMethodContext context)
  {
    auto& touches =
     self.position_touches_[self.active_strategy_index_.value_or(0)];
    const auto& position = self.strategy_trade_session_.open_position();
    if(position && touches.trade_id == position->trade_id() &&
       touches.pyramid && touches.pyramid->progress == progress) {
      const auto price = touches.pyramid->price;
      touches.pyramid.reset();
      const auto& rule = position->is_long_direction() ? self.long_position_
                                                       : self.short_position_;
      auto signal_context = self.with_open_position_context(context, *position);
      signal_context.use_touch_view();
      if(!self.pyramiding_is_paused() &&
         self.pyramiding_signal_triggered(
          rule, *self.active_snapshot_, signal_context)) {
        self.execute_pyramiding_action(price, evaluation, context);
      }
    }
  }

  void run_touch_entries(this BacktestRunner& self,
                         SeriesEvaluationResults& results,
                         double progress,
                         bool initial_allowed)
  {
    auto context = self.make_context(results);
    const auto evaluation = (*self.active_snapshot_)[1];
    if(!self.strategy_trade_session_.is_flat()) {
      self.run_touch_pyramid(progress, evaluation, context);
      return;
    }
    if(!initial_allowed) {
      return;
    }
    context.use_touch_view();
    const auto drawdown = self.current_account_state_.drawdown_ratio();
    const auto& touches =
     self.entry_touches_[self.active_strategy_index_.value_or(0)];
    const auto try_entry = [&](std::size_t side,
                               bool is_long,
                               const PositionRule& rule) {
      if(!self.has_touch(side, progress) ||
         self.closed_position_is_long_ == is_long)
        return false;
      const auto signal =
       self.evaluate_entry_signal(rule, *self.active_snapshot_, context);
      return signal.triggered && self.execute_entry_action(is_long,
                                                           touches[side]->price,
                                                           evaluation,
                                                           context,
                                                           drawdown,
                                                           signal.calls);
    };
    if(!try_entry(0, true, self.long_position_))
      try_entry(1, false, self.short_position_);
  }

  void run_signal_path(this BacktestRunner& self,
                       std::span<SeriesEvaluationResults> results,
                       auto prepare,
                       auto admit)
  {
    if(!self.uses_intrabar_orders()) {
      self.run_intrabar();
      return;
    }
    const auto after_entry = [&](double progress, double price) {
      self.run_intrabar_segment(price, price);
      self.settle_portfolio_account();
      prepare(progress);
      self.run_touch_exits(progress, price, self.intrabar_path_, results);
      self.settle_portfolio_account();
      admit(progress, false);
    };
    auto start = self.active_snapshot_->open();
    after_entry(0.0, start);
    auto previous = 0.0;
    while(previous < 3.0) {
      const auto progress =
       self.next_signal_checkpoint(previous, std::floor(previous) + 1.0);
      const auto end = self.price_at_progress(self.intrabar_path_, progress);
      self.run_intrabar_segment(start, end);
      self.mark_bar_price(end);
      self.settle_portfolio_account();
      if(progress < 3.0) {
        self.run_touch_exits(progress, end, self.intrabar_path_, results);
        self.settle_portfolio_account();
        admit(progress, true);
        after_entry(progress, end);
      }
      previous = progress;
      start = end;
    }
  }

  void store_named_series(this const BacktestRunner& self,
                          AssetSnapshot snapshot,
                          BacktestMethodContext context,
                          SeriesEvaluationResults& results)
  {
    const auto series_context = self.with_open_position_context(context);
    for(const auto& [name, method] : self.series_methods_) {
      const auto values = results.results(method);
      // Several names can share one method history. Store one value per bar.
      if(!values || values->get().size() <= self.active_timeline_index_) {
        results.put(method,
                    evaluate_series_method(method, snapshot, series_context));
      }
      results.alias(name, method);
    }
  }

  struct StrategyState {
    explicit StrategyState(CompiledStrategy strategy)
    : strategy_performance{std::move(strategy.strategy_performance)}
    , calls{strategy.calls.empty()
             ? nullptr
             : std::make_shared<const CallValues>(std::move(strategy.calls))}
    , call_table_name{std::move(strategy.call_table_name)}
    , asset_only_signals{strategy.asset_only_signals}
    , entry_filter{std::move(strategy.entry_filter)}
    , series_methods{std::move(strategy.series_methods)}
    , long_position{std::move(strategy.long_position)}
    , short_position{std::move(strategy.short_position)}
    , alternate_activation{strategy.alternate_activation}
    {
    }

    EntryCalls opening_calls;
    SeriesEvaluationResults call_cache;
    TradeSession strategy_trade_session;
    StrategySession strategy_session;
    StrategyPerformance strategy_performance;
    std::shared_ptr<const CallValues> calls;
    std::string call_table_name;
    bool asset_only_signals{};
    SeriesEvaluationResults asset_signal_cache;
    ErasedSeriesMethod<EntryFilterMethodContext> entry_filter;
    OrderedNamedRegistry<ErasedSeriesMethod<BacktestMethodContext>>
     series_methods;
    PositionRule long_position;
    PositionRule short_position;
    std::size_t pyramiding_layers{};
    AlternateStrategyActivation alternate_activation{
     AlternateStrategyActivation::Always};
    std::size_t price_exits_start_bar{};
    SeriesEvaluationResults retrospective_cache;
    bool pyramiding_signal_ready{true};
    std::optional<std::size_t> pyramiding_resume_index;
    std::optional<std::size_t> execution_strategy_trade_id;
    std::optional<std::size_t> entry_filtered_strategy_trade_id;
    std::optional<bool> closed_position_is_long;
  };

  void swap_active_strategy(this BacktestRunner& self,
                            StrategyState& state) noexcept
  {
    using std::swap;
    swap(self.strategy_trade_session_, state.strategy_trade_session);
    swap(self.strategy_session_, state.strategy_session);
    swap(self.strategy_performance_, state.strategy_performance);
    swap(self.entry_filter_, state.entry_filter);
    swap(self.series_methods_, state.series_methods);
    swap(self.long_position_, state.long_position);
    swap(self.short_position_, state.short_position);
    swap(self.pyramiding_layers_, state.pyramiding_layers);
    swap(self.price_exits_start_bar_, state.price_exits_start_bar);
    swap(self.retrospective_cache_, state.retrospective_cache);
    swap(self.pyramiding_signal_ready_, state.pyramiding_signal_ready);
    swap(self.pyramiding_resume_index_, state.pyramiding_resume_index);
    swap(self.execution_strategy_trade_id_, state.execution_strategy_trade_id);
    swap(self.entry_filtered_strategy_trade_id_,
         state.entry_filtered_strategy_trade_id);
    swap(self.closed_position_is_long_, state.closed_position_is_long);
  }

  void activate_strategy(this BacktestRunner& self, std::size_t index)
  {
    if(self.strategy_states_.empty()) {
      self.strategy_session_.strategy_index(0);
      self.execution_session_.strategy_index(0);
      return;
    }
    if(index >= self.strategy_states_.size()) {
      throw std::out_of_range{"Backtest strategy index is out of range"};
    }
    if(self.active_strategy_index_ == index) {
      return;
    }
    if(self.active_strategy_index_) {
      self.swap_active_strategy(
       self.strategy_states_[*self.active_strategy_index_]);
    }
    self.swap_active_strategy(self.strategy_states_[index]);
    self.active_strategy_index_ = index;
    self.strategy_session_.strategy_index(index);
    self.execution_session_.strategy_index(index);
  }

  const Asset& asset_;
  const Market& market_;
  const Broker& broker_;
  DrawdownAdjustment drawdown_adjustment_{};
  InsufficientCashPolicy insufficient_cash_policy_{
   InsufficientCashPolicy::Reject};
  bool portfolio_open_trade_capacity_available_{true};
  bool portfolio_combined_layer_capacity_available_{true};
  bool watchlist_member_{true};
  bool watchlist_exit_required_{};

  BacktestAccountState current_account_state_;
  double other_backtests_reserved_notional_{};
  double other_backtests_unrealized_pnl_{};
  double active_market_price_{NAN};
  double last_execution_mark_{NAN};
  std::optional<AssetSnapshot> active_snapshot_;
  std::size_t active_timeline_index_{};
  std::optional<bool> closed_position_is_long_;
  std::size_t settled_realized_exit_count_{};
  std::size_t settled_closed_trade_count_{};
  double max_drawdown_;

  std::time_t sum_of_durations_;
  double cumulative_investments_;

  std::size_t profit_count_;
  double cumulative_profits_;

  std::size_t loss_count_;
  double cumulative_losses_;

  std::size_t break_even_count_;

  TradeSession strategy_trade_session_;
  TradeSession execution_session_;
   StrategySession strategy_session_;
   StrategyPerformance strategy_performance_;
  ErasedSeriesMethod<EntryFilterMethodContext> entry_filter_;
  std::vector<EntryFilterDecision> entry_filter_decisions_;
  PositionSizingMethod position_sizing_{PositionSizingNode{}.make_method()};
  std::vector<PositionSizingDecision> position_sizing_decisions_;
   std::optional<std::size_t> execution_strategy_trade_id_;
   std::optional<std::size_t> entry_filtered_strategy_trade_id_;
  std::optional<double> campaign_unit_quantity_;
  std::optional<std::size_t> execution_owner_strategy_index_;
  std::optional<std::size_t> active_strategy_index_;
  std::shared_ptr<const ExternalAssetData> external_data_;
  std::vector<StrategyState> strategy_states_;
  bool entry_admission_open_{};
  bool needs_open_market_{};
  bool uses_intrabar_orders_{};
  bool entry_discovery_mode_{};
  const RequestedOrder* requested_order_preapproved_{};
  const PositionSizingDecision* requested_order_decision_preapproved_{};
  std::optional<RequestedOrderAction> discovered_requested_order_;
  std::vector<StrategyTimelineState> current_strategy_timeline_states_;

  OrderedNamedRegistry<ErasedSeriesMethod<BacktestMethodContext>>
   series_methods_;

  PositionRule long_position_;
  PositionRule short_position_;

  std::size_t pyramiding_layers_;
  std::size_t executed_layer_count_{};

  bool is_failed_;
  IntrabarPath intrabar_path_{IntrabarPath::CandleDirection};

  std::vector<std::array<std::optional<SignalTouch>, 2>> entry_touches_;
  std::vector<PositionTouches> position_touches_;
  std::size_t price_exits_start_bar_{};
  SeriesEvaluationResults retrospective_cache_;
  bool pyramiding_signal_ready_{true};
  std::optional<std::size_t> pyramiding_resume_index_;

  struct PriceExitTrigger {
    TradeExit::Reason reason;
    std::size_t index;
    double price;
    int priority;
  };

  auto requested_order_evaluation_snapshot(
   this const BacktestRunner& self, const RequestedOrderAction& action) noexcept
   -> AssetSnapshot
  {
    return action.evaluation_lookback() == 0
            ? *self.active_snapshot_
            : (*self.active_snapshot_)[action.evaluation_lookback()];
  }

  void validate_setup_result_count(
   this const BacktestRunner& self,
   const std::vector<SeriesEvaluationResults>& setup_series_results)
  {
    if(setup_series_results.size() != self.strategy_count()) {
      throw std::invalid_argument{"Backtest strategy result count mismatch"};
    }
  }

  auto position_calls(this const BacktestRunner& self) noexcept
   -> const EntryCalls*
  {
    if(!self.active_strategy_index_ || self.strategy_trade_session_.is_flat())
      return nullptr;
    const auto& state = self.strategy_states_[*self.active_strategy_index_];
    return &state.opening_calls;
  }

  auto call_values(this const BacktestRunner& self) noexcept
   -> const CallValues*
  {
    if(!self.active_strategy_index_)
      return nullptr;
    return self.strategy_states_[*self.active_strategy_index_].calls.get();
  }

  auto make_context(this BacktestRunner& self,
                    SeriesEvaluationResults& series_evaluation_results)
   -> BacktestMethodContext
  {
    auto context = BacktestMethodContext{
     self.series_methods_,
     series_evaluation_results,
     self.active_timeline_index_,
     self.current_account_state_,
     self.pyramiding_layers_,
     self.position_calls(),
     self.active_strategy_index_
      ? &self.strategy_states_[*self.active_strategy_index_].call_cache
      : nullptr,
     self.external_data_.get()};
    context.use_call_table(self.call_values());
    context.use_execution_candle(*self.active_snapshot_);
    if(self.strategy_trade_session_.is_open())
      context.bind_calls(self.position_calls(), self.active_timeline_index_);
    return context;
  }

  auto with_open_position_context(this const BacktestRunner& self,
                                  BacktestMethodContext context,
                                  const TradePosition& position) noexcept
   -> BacktestMethodContext
  {
    const auto direction = position.is_long_direction() ? 1.0 : -1.0;
    return context
     .with_position_prices(position.entry_price(),
                           position.latest_entry_price(),
                           position.average_price(),
                           position.risk_reference_price(),
                           direction)
     .with_position_risk_distance(position.risk_distance());
  }

  auto with_open_position_context(this const BacktestRunner& self,
                                  BacktestMethodContext context) noexcept
   -> BacktestMethodContext
  {
    if(!self.strategy_trade_session_.open_position()) {
      return context;
    }
    return self.with_open_position_context(
     std::move(context), *self.strategy_trade_session_.open_position());
  }

  auto pyramiding_signal_triggered(this BacktestRunner& self,
                                   const PositionRule& rule,
                                   const AssetSnapshot& snapshot,
                                   BacktestMethodContext context,
                                   bool at_open = false) -> bool
  {
    const auto signal = self.evaluate_rule_signal(rule.pyramiding_signal(),
                                                  rule.pyramiding_order(),
                                                  snapshot,
                                                  context,
                                                  at_open);
    if(rule.pyramiding_retrigger() == PyramidingRetrigger::EveryEvaluation) {
      return signal;
    }
    if(!signal) {
      self.pyramiding_signal_ready_ = true;
      return false;
    }
    if(!self.pyramiding_signal_ready_) {
      return false;
    }
    self.pyramiding_signal_ready_ = false;
    return true;
  }

  auto pyramiding_is_paused(this const BacktestRunner& self) noexcept -> bool
  {
    return self.pyramiding_resume_index_ &&
           self.active_timeline_index_ < *self.pyramiding_resume_index_;
  }

  void restart_pyramiding_cooldown(this BacktestRunner& self,
                                   const PositionRule& rule) noexcept
  {
    if(rule.pyramiding_cooldown() == 0) {
      self.pyramiding_resume_index_.reset();
      return;
    }
    const auto remaining_indices =
     std::numeric_limits<std::size_t>::max() - self.active_timeline_index_;
    self.pyramiding_resume_index_ =
     rule.pyramiding_cooldown() >= remaining_indices
      ? std::numeric_limits<std::size_t>::max()
      : self.active_timeline_index_ + rule.pyramiding_cooldown() + 1;
  }

  auto current_equity(this const BacktestRunner& self) noexcept -> double
  {
    return self.current_account_state_.equity();
  }

  auto current_drawdown(this const BacktestRunner& self) noexcept -> double
  {
    return self.current_account_state_.drawdown();
  }

  auto available_cash(this const BacktestRunner& self) noexcept -> double
  {
    return std::max(self.current_account_state_.capital() -
                     self.other_backtests_reserved_notional_ -
                     self.reserved_notional(),
                    0.0);
  }

  auto create_requested_order(this const BacktestRunner& self,
                              const EntryOrderSizingRequest& request,
                              PositionSizingDecision& decision)
   -> std::optional<RequestedOrder>
  {
    const auto order = size_entry_order(request, self.market_, self.broker_);
    if(!order) {
      decision.outcome = PositionSizingDecisionOutcome::SizingLimitTooSmall;
      return std::nullopt;
    }

    decision.sizing_normalized_quantity = order->requested_quantity();
    decision.entry_cost = order->requested_cost();
    decision.estimated_loss = order->requested_risk_with_fees();
    return order;
  }

  auto admit_requested_order(this BacktestRunner& self,
                             const RequestedOrder& order,
                             PositionSizingDecision& decision)
   -> std::optional<TradeEntry>
  {
    const auto& entry = order.entry();
    const auto is_pyramiding = order.pyramiding();
    if(!is_pyramiding && !self.portfolio_open_trade_capacity_available_) {
      self.execution_session_.reject_maximum_open_trades(entry);
      decision.outcome = PositionSizingDecisionOutcome::MaximumOpenTrades;
      return std::nullopt;
    }
    if(!self.portfolio_combined_layer_capacity_available_) {
      self.execution_session_.reject_maximum_combined_layers(entry);
      decision.outcome = PositionSizingDecisionOutcome::MaximumCombinedLayers;
      return std::nullopt;
    }
    const auto cash = self.available_cash();
    decision.cash_required = order.requested_cost();
    decision.cash_available = cash;
    if(order.requested_cost() <= cash) {
      decision.final_quantity = order.requested_quantity();
      decision.final_entry_cost = order.requested_cost();
      decision.outcome = PositionSizingDecisionOutcome::Executed;
      return entry;
    }

    switch(self.insufficient_cash_policy_) {
    case InsufficientCashPolicy::Reject:
      self.execution_session_.reject_insufficient_cash(
       entry, cash, order.requested_cost());
      decision.outcome = PositionSizingDecisionOutcome::InsufficientCash;
      return std::nullopt;
    case InsufficientCashPolicy::CapToAvailableCash:
      if(cash > 0.0) {
        const auto capped = size_entry_order(
         EntryOrderSizingRequest{.requested_quantity = entry.position_size(),
                                 .entry_price = entry.price(),
                                 .constraint = EntryCostBudgetConstraint{cash},
                                 .pyramiding = order.pyramiding(),
                                 .risk_distance = order.risk_distance(),
                                 .frozen_unit_quantity =
                                  order.frozen_unit_quantity()},
         self.market_,
         self.broker_);
        if(capped) {
          decision.cash_adjusted = true;
          decision.final_quantity = capped->requested_quantity();
          decision.final_entry_cost = capped->requested_cost();
          decision.outcome = PositionSizingDecisionOutcome::Executed;
          return capped->entry();
        }
      }
      decision.outcome = PositionSizingDecisionOutcome::InsufficientCash;
      return std::nullopt;
    }

    return std::nullopt;
  }

  void update_accounting(this BacktestRunner& self) noexcept
  {
    const auto& realized_exits = self.execution_session_.realized_exits();
    for(auto index = self.settled_realized_exit_count_;
        index < realized_exits.size();
        ++index) {
      const auto& realized_exit = realized_exits[index];
      self.current_account_state_.capital(
       self.current_account_state_.capital() + realized_exit.pnl());
    }
    self.settled_realized_exit_count_ = realized_exits.size();

    const auto& closed_trades = self.execution_session_.closed_trades();
    for(auto index = self.settled_closed_trade_count_;
        index < closed_trades.size();
        ++index) {
      const auto& closed_trade = closed_trades[index];
      const auto pnl = closed_trade.pnl();

      self.sum_of_durations_ += closed_trade.duration();
      self.cumulative_investments_ += closed_trade.investment();

      if(pnl > 0) {
        self.profit_count_++;
        self.cumulative_profits_ += pnl;
      } else if(pnl < 0) {
        self.loss_count_++;
        self.cumulative_losses_ += pnl;
      } else {
        self.break_even_count_++;
      }
    }
    self.settled_closed_trade_count_ = closed_trades.size();

    self.current_account_state_.unrealized_pnl(
     self.other_backtests_unrealized_pnl_ +
     self.execution_session_.unrealized_pnl());
    self.current_account_state_.update_peak_to_current_equity();
    self.max_drawdown_ = std::max(self.max_drawdown_, self.current_drawdown());
  }

  auto create_initial_entry_sizing_request(
   this const BacktestRunner& self,
   const PositionRule& position,
   bool is_long,
   double entry_price,
   const AssetSnapshot& evaluation_snapshot,
   BacktestMethodContext context,
   double current_drawdown_ratio,
    const StrategyPerformanceSnapshot& performance_snapshot,
   PositionSizingDecision& decision) -> std::optional<EntryOrderSizingRequest>
  {
    const auto direction = is_long ? 1.0 : -1.0;
    const auto initial_price_context =
     context.with_position_reference(entry_price, direction);
    const auto risk_distance =
     evaluate_series_method(position.risk_distance_method(),
                            evaluation_snapshot,
                            initial_price_context);
    if(!std::isfinite(risk_distance) || risk_distance <= 0.0) {
      throw std::runtime_error{
       "Invalid risk distance: expected a finite positive value"};
    }
    const auto evaluate_sizing = [&](double equity) {
      return self.position_sizing_.evaluate(PositionSizingContext{
       equity, entry_price, direction, performance_snapshot, [risk_distance] {
         return risk_distance;
       }});
    };
    const auto raw_evaluation =
     evaluate_sizing(self.current_account_state_.equity());
    if(!std::isfinite(raw_evaluation.requested_quantity) ||
       raw_evaluation.requested_quantity < 0.0) {
      throw std::runtime_error{"Invalid position sizing quantity"};
    }
    decision.requested_quantity = raw_evaluation.requested_quantity;
    decision.requested_limit =
     entry_order_sizing_limit(raw_evaluation.constraint);

    auto adjusted_evaluation = raw_evaluation;
    const auto sizing_equity =
     self.drawdown_adjusted_sizing_equity(current_drawdown_ratio);
    if(sizing_equity != self.current_account_state_.equity()) {
      adjusted_evaluation = evaluate_sizing(sizing_equity);
      if(!std::isfinite(adjusted_evaluation.requested_quantity) ||
         adjusted_evaluation.requested_quantity < 0.0) {
        throw std::runtime_error{"Invalid drawdown-adjusted sizing quantity"};
      }
    }
    decision.bayesian_kelly = adjusted_evaluation.bayesian_kelly;

    const auto adjusted_position_quantity = self.apply_drawdown_adjustment(
     adjusted_evaluation.requested_quantity, current_drawdown_ratio);
    const auto adjustment_multiplier =
     self.drawdown_size_multiplier(current_drawdown_ratio);
    const auto adjusted_constraint = scale_entry_order_sizing_constraint(
     adjusted_evaluation.constraint, adjustment_multiplier);
    decision.drawdown_adjusted_quantity = adjusted_position_quantity;
    decision.drawdown_adjusted_limit =
     entry_order_sizing_limit(adjusted_constraint);
    if(adjusted_position_quantity <= 0.0) {
      decision.outcome = raw_evaluation.requested_quantity > 0.0
                          ? PositionSizingDecisionOutcome::DrawdownSuppressed
                          : PositionSizingDecisionOutcome::NoPositiveSize;
      return std::nullopt;
    }

    return EntryOrderSizingRequest{
     .requested_quantity = direction * adjusted_position_quantity,
     .entry_price = entry_price,
     .constraint = adjusted_constraint,
     .pyramiding = false,
     .raw_requested_quantity = raw_evaluation.requested_quantity,
     .raw_requested_limit = decision.requested_limit,
     .drawdown_adjusted_quantity = adjusted_position_quantity,
     .drawdown_adjusted_limit = decision.drawdown_adjusted_limit,
     .risk_distance = risk_distance};
  }

  auto create_pyramiding_entry_sizing_request(this const BacktestRunner& self,
                                              bool is_long,
                                              double entry_price,
                                              PositionSizingDecision& decision)
   -> EntryOrderSizingRequest
  {
    if(!self.campaign_unit_quantity_ ||
       !std::isfinite(*self.campaign_unit_quantity_) ||
       *self.campaign_unit_quantity_ <= 0.0) {
      throw std::runtime_error{
       "Missing initial executed quantity for pyramiding entry"};
    }

    if(!self.execution_session_.open_position()) {
      throw std::runtime_error{
       "Missing execution position for pyramiding requested order"};
    }
    const auto risk_distance =
     self.execution_session_.open_position()->risk_distance();
    if(!std::isfinite(risk_distance) || risk_distance <= 0.0) {
      throw std::runtime_error{"Missing frozen risk distance for pyramiding"};
    }
    decision.requested_quantity = *self.campaign_unit_quantity_;
    const auto direction = is_long ? 1.0 : -1.0;
    return EntryOrderSizingRequest{
     .requested_quantity = direction * *self.campaign_unit_quantity_,
     .entry_price = entry_price,
     .constraint = MaximumQuantityConstraint{},
     .pyramiding = true,
     .risk_distance = risk_distance,
     .frozen_unit_quantity = self.campaign_unit_quantity_};
  }

  auto apply_drawdown_adjustment(this const BacktestRunner& self,
                                 double position_quantity,
                                 double current_drawdown_ratio) -> double
  {
    return position_quantity *
           self.drawdown_size_multiplier(current_drawdown_ratio);
  }

  auto drawdown_steps(this const BacktestRunner& self,
                      double current_drawdown_ratio) -> double
  {
    const auto drawdown_step = self.drawdown_adjustment_.drawdown_step();
    if(!std::isfinite(current_drawdown_ratio) ||
       !std::isfinite(drawdown_step) || drawdown_step <= 0.0) {
      throw std::runtime_error{"Invalid drawdown adjustment"};
    }
    return std::floor(std::max(current_drawdown_ratio, 0.0) / drawdown_step);
  }

  auto drawdown_size_multiplier(this const BacktestRunner& self,
                                double current_drawdown_ratio) -> double
  {
    const auto& adjustment = self.drawdown_adjustment_;
    if(!adjustment.enabled()) {
      return 1.0;
    }
    return std::max(1.0 - self.drawdown_steps(current_drawdown_ratio) *
                           adjustment.size_reduction(),
                    0.0);
  }

  auto drawdown_adjusted_sizing_equity(this const BacktestRunner& self,
                                       double current_drawdown_ratio) -> double
  {
    const auto& adjustment = self.drawdown_adjustment_;
    if(!adjustment.enabled() || adjustment.notional_equity_reduction() == 0.0) {
      return self.current_account_state_.equity();
    }
    const auto multiplier =
     std::max(1.0 - self.drawdown_steps(current_drawdown_ratio) *
                     adjustment.notional_equity_reduction(),
              0.0);
    return self.current_account_state_.effective_peak_equity() * multiplier;
  }

  auto stop_target_reference_price(this const BacktestRunner&,
                                   const PositionRule& position,
                                   const TradePosition& open_position,
                                   const TradeEntry& entry,
                                   bool is_pyramiding) noexcept -> double
  {
    const auto entry_price = entry.price();
    const auto average_price = open_position.average_price();
    if(!is_pyramiding) {
      return average_price;
    }

    const auto is_long = open_position.is_long_direction();
    const auto is_favorable =
     is_long ? entry_price >= average_price : entry_price <= average_price;
    const auto reference = is_favorable
                            ? position.favorable_stop_target_reference()
                            : position.unfavorable_stop_target_reference();

    switch(reference) {
    case StopTargetReferencePrice::LatestEntryPrice:
      return entry_price;
    case StopTargetReferencePrice::AveragePrice:
      return average_price;
    case StopTargetReferencePrice::InitialEntryPrice:
      return open_position.entry_price();
    }

    return entry_price;
  }

  void update_stop_target_prices(this const BacktestRunner& self,
                                 TradePosition& open_position,
                                 const TradeEntry& entry,
                                 const PositionRule& position,
                                 bool is_pyramiding,
                                 const AssetSnapshot& asset_snapshot,
                                 BacktestMethodContext context)
  {
    const auto direction = open_position.is_long_direction() ? 1.0 : -1.0;
    const auto initial_entry_price = open_position.entry_price();
    const auto latest_entry_price = entry.price();
    const auto average_price = open_position.average_price();
    const auto reference_price = self.stop_target_reference_price(
     position, open_position, entry, is_pyramiding);
    const auto stop_context = context.with_position_prices(initial_entry_price,
                                                           latest_entry_price,
                                                           average_price,
                                                           reference_price,
                                                           direction);
    const auto risk_distance = [&] {
      if(is_pyramiding) {
        return open_position.risk_distance();
      }
      if(self.requested_order_preapproved_) {
        return self.requested_order_preapproved_->risk_distance();
      }
      return evaluate_series_method(
       position.risk_distance_method(), asset_snapshot, stop_context);
    }();
    if(!std::isfinite(risk_distance) || risk_distance <= 0.0) {
      throw std::runtime_error{
       "Invalid risk distance: expected a finite positive value"};
    }
    const auto target_context =
     stop_context.with_position_risk_distance(risk_distance);

    const auto previous_stop_levels = open_position.stop_loss_levels();
    const auto stop_is_eligible = [&](std::size_t target_index) {
      if(position.stop_losses_activation() == ExitActivation::Simultaneous) {
        return true;
      }
      for(auto index = std::size_t{0}; index < position.stop_losses().size();
          ++index) {
        if(!position.stop_losses()[index].enabled()) {
          continue;
        }
        const auto consumed = index < previous_stop_levels.size() &&
                              previous_stop_levels[index].consumed();
        if(!consumed) {
          return index == target_index;
        }
      }
      return false;
    };
    auto stop_levels = std::vector<StopLossLevel>{};
    stop_levels.reserve(position.stop_losses().size());
    for(auto index = std::size_t{0}; index < position.stop_losses().size();
        ++index) {
      const auto& stop_loss = position.stop_losses()[index];
      const auto evaluated_price = evaluate_series_method(
       stop_loss.price_method(), asset_snapshot, target_context);
      if(stop_loss.enabled() && !std::isfinite(evaluated_price)) {
        throw std::runtime_error{"Invalid stop price for stop-loss exit"};
      }
      const auto has_previous = index < previous_stop_levels.size();
      const auto consumed =
       has_previous ? previous_stop_levels[index].consumed() : false;
      auto effective_price = evaluated_price;
      auto trail_distance = NAN;
      auto favorable_anchor = NAN;
      if(stop_loss.trailing()) {
        trail_distance = direction * (reference_price - evaluated_price);
        if(stop_loss.enabled() &&
           (!std::isfinite(trail_distance) || trail_distance < 0.0)) {
          throw std::runtime_error{
           "Invalid trailing stop: expected a non-negative directional "
           "distance"};
        }
        if(has_previous &&
           std::isfinite(previous_stop_levels[index].favorable_anchor())) {
          favorable_anchor = previous_stop_levels[index].favorable_anchor();
        } else if(stop_is_eligible(index) && !consumed) {
          favorable_anchor = entry.price();
        }
        if(std::isfinite(favorable_anchor)) {
          const auto ratcheted_price =
           favorable_anchor - direction * trail_distance;
          effective_price = open_position.is_long_direction()
                             ? std::max(effective_price, ratcheted_price)
                             : std::min(effective_price, ratcheted_price);
        }
      }
      if(is_pyramiding && has_previous &&
         std::isfinite(previous_stop_levels[index].effective_price())) {
        effective_price =
         open_position.is_long_direction()
          ? std::max(effective_price,
                     previous_stop_levels[index].effective_price())
          : std::min(effective_price,
                     previous_stop_levels[index].effective_price());
      }
      stop_levels.emplace_back(evaluated_price,
                               effective_price,
                               stop_loss.enabled(),
                               stop_loss.trailing(),
                               consumed,
                               trail_distance,
                               favorable_anchor);
    }

    const auto previous_levels = open_position.take_profit_levels();
    auto levels = std::vector<TakeProfitLevel>{};
    levels.reserve(position.take_profits().size());
    for(auto index = std::size_t{0}; index < position.take_profits().size();
        ++index) {
      const auto& take_profit = position.take_profits()[index];
      const auto target_price = evaluate_series_method(
       take_profit.price_method(), asset_snapshot, target_context);
      if(take_profit.enabled() && !std::isfinite(target_price)) {
        throw std::runtime_error{"Invalid target price for take-profit exit"};
      }
      const auto consumed = index < previous_levels.size()
                             ? previous_levels[index].consumed()
                             : false;
      levels.emplace_back(target_price, take_profit.enabled(), consumed);
    }

    const auto previous_exit_states = open_position.signal_exit_states();
    auto exit_states = std::vector<SignalExitState>{};
    exit_states.reserve(position.signal_exits().size());
    for(auto index = std::size_t{0}; index < position.signal_exits().size();
        ++index) {
      const auto consumed = index < previous_exit_states.size()
                             ? previous_exit_states[index].consumed()
                             : false;
      exit_states.emplace_back(position.signal_exits()[index].enabled(),
                               consumed);
    }

    open_position.stop_loss_levels(std::move(stop_levels));
    open_position.risk_distance(risk_distance);
    open_position.risk_reference_price(reference_price);
    open_position.risk_boundary_price(reference_price -
                                      direction * risk_distance);
    open_position.take_profit_levels(std::move(levels));
    open_position.signal_exit_states(std::move(exit_states));
  }

  auto
  make_exit_trade(this const BacktestRunner& self,
                  double remaining_position_size,
                  double exit_price,
                  TradeExit::Reason reason,
                  double reduce,
                  std::optional<std::size_t> stop_loss_index = std::nullopt,
                  std::optional<std::size_t> take_profit_index = std::nullopt,
                  std::optional<std::size_t> signal_exit_index = std::nullopt)
   -> std::optional<TradeExit>
  {
    if(!std::isfinite(reduce) || reduce <= 0.0 || reduce > 1.0) {
      throw std::runtime_error{"Invalid exit reduce value: expected (0, 1]"};
    }

    const auto remaining_quantity = std::abs(remaining_position_size);
    if(remaining_quantity == 0.0) {
      return std::nullopt;
    }

    auto exit_quantity = remaining_quantity;
    if(reduce < 1.0) {
      const auto quantity_step = self.market_.quantity_step();
      const auto minimum_quantity = self.market_.min_order_quantity();
      const auto snap_to_integer = [](double value) noexcept {
        const auto nearest_integer = std::round(value);
        const auto tolerance = 1e-12 * std::max(1.0, std::abs(value));
        return std::abs(value - nearest_integer) <= tolerance ? nearest_integer
                                                              : value;
      };
      const auto minimum_valid_quantity =
       quantity_step > 0.0
        ? std::max(quantity_step,
                   quantity_step * std::ceil(snap_to_integer(minimum_quantity /
                                                             quantity_step)))
        : minimum_quantity;

      exit_quantity = remaining_quantity * reduce;
      if(quantity_step > 0.0) {
        const auto step_ratio = snap_to_integer(exit_quantity / quantity_step);

        exit_quantity = quantity_step * std::floor(step_ratio + 0.5);
      }

      exit_quantity = std::max(exit_quantity, minimum_valid_quantity);
      exit_quantity = std::min(exit_quantity, remaining_quantity);

      const auto remaining_after_exit = remaining_quantity - exit_quantity;
      if(remaining_after_exit > 0.0 &&
         remaining_after_exit < minimum_valid_quantity) {
        exit_quantity = remaining_quantity;
      }
    }

    exit_quantity = std::min(exit_quantity, remaining_quantity);
    const auto direction = remaining_position_size > 0.0 ? 1.0 : -1.0;
    return TradeExit{direction * exit_quantity,
                     exit_price,
                     reason,
                     stop_loss_index,
                     take_profit_index,
                     signal_exit_index};
  }

  auto make_strategy_exit_trade(
   this const BacktestRunner&,
   double remaining_position_size,
   double exit_price,
   TradeExit::Reason reason,
   double reduce,
   std::optional<std::size_t> stop_loss_index = std::nullopt,
   std::optional<std::size_t> take_profit_index = std::nullopt,
   std::optional<std::size_t> signal_exit_index = std::nullopt)
   -> std::optional<TradeExit>
  {
    if(!std::isfinite(reduce) || reduce <= 0.0 || reduce > 1.0) {
      throw std::runtime_error{"Invalid exit reduce value: expected (0, 1]"};
    }
    const auto remaining_quantity = std::abs(remaining_position_size);
    if(remaining_quantity == 0.0) {
      return std::nullopt;
    }
    const auto direction = remaining_position_size > 0.0 ? 1.0 : -1.0;
    return TradeExit{direction * remaining_quantity * reduce,
                     exit_price,
                     reason,
                     stop_loss_index,
                     take_profit_index,
                     signal_exit_index};
  }

  void sync_execution_position_state(this BacktestRunner& self)
  {
    if(self.watchlist_exit_required_ || !self.execution_strategy_trade_id_ ||
       !self.strategy_trade_session_.open_position() ||
       !self.execution_session_.open_position()) {
      return;
    }
    const auto& source = *self.strategy_trade_session_.open_position();
    auto& target = *self.execution_session_.open_position();
    target.stop_loss_levels(source.stop_loss_levels());
    target.take_profit_levels(source.take_profit_levels());
    target.signal_exit_states(source.signal_exit_states());
    target.risk_distance(source.risk_distance());
    target.risk_reference_price(source.risk_reference_price());
    target.risk_boundary_price(source.risk_boundary_price());
    self.execution_session_.sync_latest_event_with_open_position();
  }

  void observe_strategy_closure(this BacktestRunner& self)
  {
    if(!self.strategy_session_.closed_positions().empty()) {
      self.strategy_performance_.observe(
       self.strategy_session_.closed_positions().back());
    }
  }

  void reset_pyramiding_campaign(this BacktestRunner& self) noexcept
  {
    self.pyramiding_layers_ = 0;
    self.pyramiding_signal_ready_ = true;
    self.pyramiding_resume_index_.reset();
    self.execution_strategy_trade_id_.reset();
    self.entry_filtered_strategy_trade_id_.reset();
    const auto active_index = self.active_strategy_index_.value_or(0);
    if(!self.watchlist_exit_required_ &&
       (!self.execution_owner_strategy_index_ ||
        *self.execution_owner_strategy_index_ == active_index)) {
      self.campaign_unit_quantity_.reset();
      self.executed_layer_count_ = 0;
      self.execution_owner_strategy_index_.reset();
    }
  }

  void record_strategy_exit(this BacktestRunner& self,
                            TradeExit::Reason reason,
                            double price,
                            double reduce,
                            std::optional<std::size_t> rule_index)
  {
    const auto type = [&] {
      switch(reason) {
      case TradeExit::Reason::stop_loss:
        return StrategyIntentType::StopLoss;
      case TradeExit::Reason::take_profit:
        return StrategyIntentType::TakeProfit;
      case TradeExit::Reason::signal:
      default:
        return StrategyIntentType::SignalExit;
      }
    }();
    self.strategy_session_.exit(type, price, reduce, rule_index);
    self.observe_strategy_closure();
  }

  void mirror_execution_exit(
   this BacktestRunner& self,
   double price,
   TradeExit::Reason reason,
   double reduce,
   std::optional<std::size_t> stop_loss_index = std::nullopt,
   std::optional<std::size_t> take_profit_index = std::nullopt,
   std::optional<std::size_t> signal_exit_index = std::nullopt)
  {
    if(self.watchlist_exit_required_ || !self.execution_strategy_trade_id_ ||
       !self.execution_session_.open_position()) {
      return;
    }
    auto exit = self.make_exit_trade(
     self.execution_session_.open_position()->position_size(),
     price,
     reason,
     reduce,
     stop_loss_index,
     take_profit_index,
     signal_exit_index);
    if(!exit) {
      return;
    }
    const auto fee = self.broker_.calculate_fee(*exit);
    self.execution_session_.exit_position(*exit, fee);
  }

  auto stop_is_eligible(this const BacktestRunner& self,
                        const TradePosition& position,
                        const PositionRule& rule,
                        std::size_t target) noexcept -> bool
  {
    if(target >= position.stop_loss_levels().size() ||
       !position.stop_loss_levels()[target].active()) {
      return false;
    }
    if(rule.stop_losses_activation() == ExitActivation::Simultaneous) {
      return true;
    }
    for(auto index = std::size_t{0}; index < rule.stop_losses().size();
        ++index) {
      if(index < position.stop_loss_levels().size() &&
         position.stop_loss_levels()[index].active()) {
        return index == target;
      }
    }
    return false;
  }

  auto take_profit_is_eligible(this const BacktestRunner& self,
                               const TradePosition& position,
                               const PositionRule& rule,
                               std::size_t target) noexcept -> bool
  {
    if(target >= position.take_profit_levels().size() ||
       !position.take_profit_levels()[target].active()) {
      return false;
    }
    if(rule.take_profits_activation() == ExitActivation::Simultaneous) {
      return true;
    }
    for(auto index = std::size_t{0}; index < rule.take_profits().size();
        ++index) {
      if(index < position.take_profit_levels().size() &&
         position.take_profit_levels()[index].active()) {
        return index == target;
      }
    }
    return false;
  }

  auto signal_exit_is_eligible(this const BacktestRunner& self,
                               const TradePosition& position,
                               const PositionRule& rule,
                               std::size_t target) noexcept -> bool
  {
    if(target >= position.signal_exit_states().size() ||
       !position.signal_exit_states()[target].active()) {
      return false;
    }
    if(rule.signal_exits_activation() == ExitActivation::Simultaneous) {
      return true;
    }
    for(auto index = std::size_t{0}; index < rule.signal_exits().size();
        ++index) {
      if(index < position.signal_exit_states().size() &&
         position.signal_exit_states()[index].active()) {
        return index == target;
      }
    }
    return false;
  }

  void activate_trailing_stops(this BacktestRunner& self, double current_price)
  {
    if(!self.strategy_trade_session_.open_position()) {
      return;
    }
    auto& position = *self.strategy_trade_session_.open_position();
    const auto& rule =
     position.is_long_direction() ? self.long_position_ : self.short_position_;
    for(auto index = std::size_t{0}; index < rule.stop_losses().size();
        ++index) {
      if(self.stop_is_eligible(position, rule, index) &&
         rule.stop_losses()[index].trailing()) {
        position.update_trailing_stop(index, current_price);
      }
    }
    self.sync_execution_position_state();
  }

  auto immediate_price_exit(this const BacktestRunner& self,
                            double current_price)
   -> std::optional<PriceExitTrigger>
  {
    if(!self.strategy_trade_session_.open_position()) {
      return std::nullopt;
    }
    const auto& position = *self.strategy_trade_session_.open_position();
    const auto& rule =
     position.is_long_direction() ? self.long_position_ : self.short_position_;
    auto result = std::optional<PriceExitTrigger>{};
    const auto consider = [&](PriceExitTrigger trigger) {
      if(!result || trigger.priority < result->priority ||
         (trigger.priority == result->priority &&
          trigger.index < result->index)) {
        result = trigger;
      }
    };

    for(auto index = std::size_t{0}; index < rule.stop_losses().size();
        ++index) {
      if(!self.stop_is_eligible(position, rule, index)) {
        continue;
      }
      const auto price = position.stop_loss_levels()[index].effective_price();
      const auto marketable = position.is_long_direction()
                               ? current_price <= price
                               : current_price >= price;
      if(marketable) {
        consider({TradeExit::Reason::stop_loss, index, current_price, 0});
      }
    }
    for(auto index = std::size_t{0}; index < rule.take_profits().size();
        ++index) {
      if(!self.take_profit_is_eligible(position, rule, index)) {
        continue;
      }
      const auto price = position.take_profit_levels()[index].price();
      const auto marketable = position.is_long_direction()
                               ? current_price >= price
                               : current_price <= price;
      if(marketable) {
        consider({TradeExit::Reason::take_profit, index, current_price, 1});
      }
    }
    return result;
  }

  auto next_segment_exit(this const BacktestRunner& self,
                         double start,
                         double end) -> std::optional<PriceExitTrigger>
  {
    if(!self.strategy_trade_session_.open_position() || start == end) {
      return std::nullopt;
    }
    const auto& position = *self.strategy_trade_session_.open_position();
    const auto& rule =
     position.is_long_direction() ? self.long_position_ : self.short_position_;
    const auto rising = end > start;
    auto result = std::optional<PriceExitTrigger>{};
    const auto consider = [&](PriceExitTrigger trigger) {
      const auto distance = std::abs(trigger.price - start);
      const auto result_distance = result
                                    ? std::abs(result->price - start)
                                    : std::numeric_limits<double>::infinity();
      if(!result || distance < result_distance ||
         (distance == result_distance &&
          (trigger.priority < result->priority ||
           (trigger.priority == result->priority &&
            trigger.index < result->index)))) {
        result = trigger;
      }
    };

    for(auto index = std::size_t{0}; index < rule.stop_losses().size();
        ++index) {
      if(!self.stop_is_eligible(position, rule, index)) {
        continue;
      }
      const auto price = position.stop_loss_levels()[index].effective_price();
      const auto direction_matches =
       position.is_long_direction() ? !rising : rising;
      if(direction_matches && price >= std::min(start, end) &&
         price <= std::max(start, end)) {
        consider({TradeExit::Reason::stop_loss, index, price, 0});
      }
    }
    for(auto index = std::size_t{0}; index < rule.take_profits().size();
        ++index) {
      if(!self.take_profit_is_eligible(position, rule, index)) {
        continue;
      }
      const auto price = position.take_profit_levels()[index].price();
      const auto direction_matches =
       position.is_long_direction() ? rising : !rising;
      if(direction_matches && price >= std::min(start, end) &&
         price <= std::max(start, end)) {
        consider({TradeExit::Reason::take_profit, index, price, 1});
      }
    }
    return result;
  }

  auto execute_price_exit(this BacktestRunner& self,
                          const PriceExitTrigger& trigger,
                          std::optional<bool>& closed_position_is_long) -> bool
  {
    if(!self.strategy_trade_session_.open_position()) {
      return false;
    }
    const auto& position = *self.strategy_trade_session_.open_position();
    const auto was_long = position.is_long_direction();
    const auto& rule = was_long ? self.long_position_ : self.short_position_;
    const auto reduce = trigger.reason == TradeExit::Reason::stop_loss
                         ? rule.stop_losses()[trigger.index].reduce()
                         : rule.take_profits()[trigger.index].reduce();
    const auto stop_index = trigger.reason == TradeExit::Reason::stop_loss
                             ? std::optional{trigger.index}
                             : std::nullopt;
    const auto target_index = trigger.reason == TradeExit::Reason::take_profit
                               ? std::optional{trigger.index}
                               : std::nullopt;
    auto exit = self.make_strategy_exit_trade(position.position_size(),
                                              trigger.price,
                                              trigger.reason,
                                              reduce,
                                              stop_index,
                                              target_index);
    if(!exit) {
      return false;
    }
    self.strategy_trade_session_.exit_position(*exit);
    self.record_strategy_exit(
     trigger.reason, trigger.price, reduce, trigger.index);
    self.mirror_execution_exit(
     trigger.price, trigger.reason, reduce, stop_index, target_index);
    if(self.strategy_trade_session_.is_flat()) {
      closed_position_is_long = was_long;
      self.reset_pyramiding_campaign();
    }
    return true;
  }

  auto process_open_price(this BacktestRunner& self,
                          double open,
                          std::optional<bool>& closed_position_is_long) -> bool
  {
    if(!usable_trade_price(open) ||
       self.active_timeline_index_ < self.price_exits_start_bar_) {
      return false;
    }
    auto filled = false;
    while(const auto trigger = self.immediate_price_exit(open)) {
      filled =
       self.execute_price_exit(*trigger, closed_position_is_long) || filled;
      if(self.strategy_trade_session_.is_flat()) {
        return filled;
      }
    }
    self.activate_trailing_stops(open);
    return filled;
  }

  void process_price_segment(this BacktestRunner& self,
                             double start,
                             double end,
                             std::optional<bool>& closed_position_is_long)
  {
    if(!usable_trade_price(start) || !usable_trade_price(end) ||
       self.active_timeline_index_ < self.price_exits_start_bar_) {
      return;
    }
    auto current = start;
    while(self.strategy_trade_session_.is_open()) {
      self.activate_trailing_stops(current);
      if(const auto immediate = self.immediate_price_exit(current)) {
        self.execute_price_exit(*immediate, closed_position_is_long);
        continue;
      }
      const auto trigger = self.next_segment_exit(current, end);
      if(!trigger) {
        self.activate_trailing_stops(end);
        return;
      }
      self.activate_trailing_stops(trigger->price);
      current = trigger->price;
      self.execute_price_exit(*trigger, closed_position_is_long);
    }
  }

  auto execute_signal_exit(this BacktestRunner& self,
                           std::size_t index,
                           double price,
                           std::optional<bool>& closed_position_is_long) -> bool
  {
    const auto& position = self.strategy_trade_session_.open_position();
    if(!position || !usable_trade_price(price)) {
      return false;
    }
    const auto was_long = position->is_long_direction();
    const auto& rule = was_long ? self.long_position_ : self.short_position_;
    if(index >= rule.signal_exits().size() ||
       !self.signal_exit_is_eligible(*position, rule, index)) {
      return false;
    }
    const auto reduce = rule.signal_exits()[index].reduce();
    const auto exit = self.make_strategy_exit_trade(position->position_size(),
                                                    price,
                                                    TradeExit::Reason::signal,
                                                    reduce,
                                                    std::nullopt,
                                                    std::nullopt,
                                                    index);
    if(!exit) {
      return false;
    }
    self.strategy_trade_session_.exit_position(*exit);
    self.record_strategy_exit(TradeExit::Reason::signal, price, reduce, index);
    self.mirror_execution_exit(price,
                               TradeExit::Reason::signal,
                               reduce,
                               std::nullopt,
                               std::nullopt,
                               index);
    if(self.strategy_trade_session_.is_flat()) {
      closed_position_is_long = was_long;
      self.reset_pyramiding_campaign();
    }
    return true;
  }

  auto open_signal_exit_indices(this BacktestRunner& self,
                                const TradePosition& position,
                                SeriesEvaluationResults& results)
   -> std::vector<std::size_t>
  {
    const auto& rule =
     position.is_long_direction() ? self.long_position_ : self.short_position_;
    auto context =
     self.with_open_position_context(self.make_context(results), position);
    auto indices = std::vector<std::size_t>{};
    for(std::size_t i = 0; i < rule.signal_exits().size(); ++i) {
      const auto& exit = rule.signal_exits()[i];
      if(i < position.signal_exit_states().size() &&
         position.signal_exit_states()[i].active() && exit.order().at_open() &&
         self.evaluate_rule_signal(exit.signal_method(),
                                   exit.order(),
                                   *self.active_snapshot_,
                                   context,
                                   true)) {
        indices.push_back(i);
      }
    }
    return indices;
  }

  auto execute_signal_exits(this BacktestRunner& self,
                            double price,
                            const AssetSnapshot& snapshot,
                            BacktestMethodContext context,
                            std::optional<bool>& closed_position_is_long)
   -> bool
  {
    if(!self.strategy_trade_session_.open_position()) {
      return false;
    }
    const auto& position = *self.strategy_trade_session_.open_position();
    const auto& rule =
     position.is_long_direction() ? self.long_position_ : self.short_position_;
    const auto position_context =
     self.with_open_position_context(context, position);
    const auto& touches =
     self.position_touches_[self.active_strategy_index_.value_or(0)];
    auto fills = std::vector<std::pair<std::size_t, double>>{};
    for(auto index = std::size_t{0}; index < rule.signal_exits().size();
        ++index) {
      const auto& signal_exit = rule.signal_exits()[index];
      const auto& order = signal_exit.order();
      if(index >= position.signal_exit_states().size() ||
         !position.signal_exit_states()[index].enabled() ||
         position.signal_exit_states()[index].consumed()) {
        continue;
      }
      const auto close_signal =
       order.at_close() &&
       self.evaluate_rule_signal(
        signal_exit.signal_method(), order, snapshot, position_context);
      if(close_signal) {
        fills.emplace_back(index, price);
      } else if(touches.trade_id == position.trade_id()) {
        const auto touch =
         std::ranges::find_if(touches.exits, [&](const auto& event) {
           return event.first == index && event.second.progress == 3.0;
         });
        if(touch != touches.exits.end()) {
          auto touch_context = position_context;
          touch_context.use_touch_view();
          if(self.evaluate_rule_signal(
              signal_exit.signal_method(), order, snapshot, touch_context))
            fills.emplace_back(index, touch->second.price);
        }
      }
    }
    auto filled = false;
    for(const auto& [index, fill_price] : fills) {
      filled =
       self.execute_signal_exit(index, fill_price, closed_position_is_long) ||
       filled;
    }
    return filled;
  }

  auto commit_strategy_entry(this BacktestRunner& self,
                             bool is_long,
                             double price,
                             const PositionRule& rule,
                             bool is_pyramiding,
                             const AssetSnapshot& evaluation_snapshot,
                             BacktestMethodContext context)
   -> const StrategyIntent&
  {
    if(!is_pyramiding) {
      self.pyramiding_signal_ready_ = true;
      self.price_exits_start_bar_ =
       self.active_timeline_index_ +
       (rule.price_exits_start() == PriceExitsStart::NextBar);
      if(self.active_strategy_index_)
        self.strategy_states_[*self.active_strategy_index_].opening_calls =
         context.bound_calls() ? *context.bound_calls() : EntryCalls{};
    }
    const auto strategy_entry = TradeEntry{is_long ? 1.0 : -1.0, price};
    self.strategy_trade_session_.entry_position(strategy_entry);
    auto& position = *self.strategy_trade_session_.open_position();
    self.update_stop_target_prices(position,
                                   strategy_entry,
                                   rule,
                                   is_pyramiding,
                                   evaluation_snapshot,
                                   context);
    self.strategy_trade_session_.sync_latest_event_with_open_position();
    if(is_pyramiding) {
      ++self.pyramiding_layers_;
    } else {
      self.pyramiding_layers_ = 1;
    }
    self.restart_pyramiding_cooldown(rule);
    const auto direction =
     is_long ? StrategyDirection::Long : StrategyDirection::Short;
    return self.strategy_session_.enter(direction, price, is_pyramiding);
  }

  auto active_entry_filtered_position(this const BacktestRunner& self) noexcept
   -> bool
  {
    const auto position = self.strategy_session_.position();
    return position && self.entry_filtered_strategy_trade_id_ &&
           position->strategy_trade_id() ==
            *self.entry_filtered_strategy_trade_id_;
  }

  auto active_setup_execution_eligible(this const BacktestRunner& self) noexcept
   -> bool
  {
    if(self.strategy_states_.empty() || !self.active_strategy_index_ ||
       *self.active_strategy_index_ == 0) {
      return true;
    }
    const auto index = *self.active_strategy_index_;
    if(self.strategy_states_[index].alternate_activation ==
        AlternateStrategyActivation::Always) {
      return true;
    }
    const auto& previous = self.strategy_states_[index - 1];
    const auto previous_position = previous.strategy_session.position();
    return previous_position && previous.entry_filtered_strategy_trade_id &&
           previous_position->strategy_trade_id() ==
            *previous.entry_filtered_strategy_trade_id;
  }

  auto execute_entry_action(this BacktestRunner& self,
                            bool is_long,
                            double price,
                            const AssetSnapshot& evaluation_snapshot,
                            BacktestMethodContext context,
                            double current_drawdown_ratio,
                            const EntryCalls& calls = {}) -> bool
  {
    if(!usable_trade_price(price)) {
      return false;
    }
    const auto& rule = is_long ? self.long_position_ : self.short_position_;
    const auto direction =
     is_long ? StrategyDirection::Long : StrategyDirection::Short;
    const auto performance_snapshot = self.strategy_performance_.snapshot();
    auto sizing_decision =
     self.requested_order_decision_preapproved_
      ? *self.requested_order_decision_preapproved_
      : PositionSizingDecision{
          .strategy_index = self.active_strategy_index_.value_or(0),
         .direction = direction,
         .pyramiding = false,
         .method = std::string{self.position_sizing_.name()},
         .entry_price = price,
         .outcome = PositionSizingDecisionOutcome::EntryFiltered};
    if(self.active_strategy_index_ && !calls.empty()) {
      auto& state = self.strategy_states_[*self.active_strategy_index_];
      if(state.opening_calls != calls)
        state.call_cache.clear();
      sizing_decision.call_table = state.call_table_name;
      sizing_decision.call_row = calls.front()->row;
    }
    context.bind_calls(&calls, evaluation_snapshot.index());
    const auto preapproved = self.requested_order_preapproved_ != nullptr;
    const auto watchlist_blocked =
     !self.watchlist_member_ || self.watchlist_exit_required_;
    const auto execution_blocked =
     !preapproved &&
     (watchlist_blocked || !self.entry_admission_open_ ||
      self.execution_session_.is_open());
    const auto alternate_inactive =
     !preapproved && !self.active_setup_execution_eligible();
    if(!preapproved &&
       (watchlist_blocked ||
        (!self.strategy_states_.empty() &&
         (execution_blocked || alternate_inactive)))) {
      sizing_decision.outcome =
       execution_blocked ? PositionSizingDecisionOutcome::ShadowOnly
                         : PositionSizingDecisionOutcome::AlternateInactive;
      const auto& intent = self.commit_strategy_entry(
       is_long, price, rule, false, evaluation_snapshot, context);
      sizing_decision.intent_id = intent.intent_id();
      sizing_decision.strategy_trade_id = intent.strategy_trade_id();
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }
    if(!preapproved && !self.strategy_states_.empty()) {
      self.entry_admission_open_ = false;
    }

    auto requested_order = std::optional<RequestedOrder>{};
    if(preapproved) {
      requested_order = *self.requested_order_preapproved_;
    } else if(const auto sizing_request =
               self.create_initial_entry_sizing_request(rule,
                                                        is_long,
                                                        price,
                                                        evaluation_snapshot,
                                                        context,
                                                        current_drawdown_ratio,
                                                        performance_snapshot,
                                                        sizing_decision)) {
      requested_order =
       self.create_requested_order(*sizing_request, sizing_decision);
    }
    if(!requested_order) {
      const auto& intent = self.commit_strategy_entry(
       is_long, price, rule, false, evaluation_snapshot, context);
      sizing_decision.intent_id = intent.intent_id();
      sizing_decision.strategy_trade_id = intent.strategy_trade_id();
      self.execution_strategy_trade_id_.reset();
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }

    const auto allowed =
     preapproved ||
     static_cast<bool>(evaluate_series_method(
      self.entry_filter_,
      evaluation_snapshot,
      EntryFilterMethodContext{
       self.current_account_state_, performance_snapshot, *requested_order}));
    if(!allowed) {
      if(!self.strategy_states_.empty()) {
        self.entry_admission_open_ = true;
      }
      const auto& intent = self.commit_strategy_entry(
       is_long, price, rule, false, evaluation_snapshot, context);
      sizing_decision.intent_id = intent.intent_id();
      sizing_decision.strategy_trade_id = intent.strategy_trade_id();
      self.entry_filter_decisions_.emplace_back(
        intent.intent_id(), false, self.active_strategy_index_.value_or(0));
      self.entry_filtered_strategy_trade_id_ = intent.strategy_trade_id();
      self.execution_strategy_trade_id_.reset();
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }

    if(self.entry_discovery_mode_ && requested_order) {
      self.discovered_requested_order_.emplace(
       self.active_strategy_index_.value_or(0),
       std::move(*requested_order),
       performance_snapshot,
       evaluation_snapshot.lookback() - self.active_snapshot_->lookback(),
       std::move(sizing_decision),
       self.position_sizing_decisions_.size(),
       self.entry_filter_decisions_.size(),
       calls);
      return true;
    }
    const auto entry =
     requested_order
      ? self.admit_requested_order(*requested_order, sizing_decision)
      : std::nullopt;
    if(sizing_decision.outcome ==
       PositionSizingDecisionOutcome::MaximumCombinedLayers) {
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }
    const auto& intent = self.commit_strategy_entry(
     is_long, price, rule, false, evaluation_snapshot, context);
    sizing_decision.intent_id = intent.intent_id();
    sizing_decision.strategy_trade_id = intent.strategy_trade_id();
    self.entry_filter_decisions_.emplace_back(
      intent.intent_id(), true, self.active_strategy_index_.value_or(0));
    if(!entry) {
      self.execution_strategy_trade_id_.reset();
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }
    const auto fee = self.broker_.calculate_fee(*entry);
    self.execution_session_.entry_position(*entry, fee);
    self.campaign_unit_quantity_ = std::abs(entry->position_size());
    self.executed_layer_count_ = 1;
    self.execution_strategy_trade_id_ = intent.strategy_trade_id();
    self.execution_owner_strategy_index_ =
     self.active_strategy_index_.value_or(0);
    self.sync_execution_position_state();
    self.position_sizing_decisions_.push_back(std::move(sizing_decision));
    return true;
  }

  auto execute_pyramiding_action(this BacktestRunner& self,
                                 double price,
                                 const AssetSnapshot& evaluation_snapshot,
                                 BacktestMethodContext context) -> bool
  {
    if(!self.strategy_trade_session_.open_position() ||
       !usable_trade_price(price)) {
      return false;
    }
    const auto is_long =
     self.strategy_trade_session_.open_position()->is_long_direction();
    const auto& rule = is_long ? self.long_position_ : self.short_position_;
    if(self.pyramiding_layers_ >= rule.pyramiding_max_layers()) {
      return false;
    }
    const auto direction =
     is_long ? StrategyDirection::Long : StrategyDirection::Short;
    const auto performance_snapshot = self.strategy_performance_.snapshot();
    const auto strategy_position = self.strategy_session_.position();
    auto sizing_decision =
     self.requested_order_decision_preapproved_
      ? *self.requested_order_decision_preapproved_
      : PositionSizingDecision{
         .strategy_trade_id =
          strategy_position ? strategy_position->strategy_trade_id() : 0,
          .strategy_index = self.active_strategy_index_.value_or(0),
         .direction = direction,
         .pyramiding = true,
         .method = std::string{self.position_sizing_.name()},
         .entry_price = price,
         .outcome = PositionSizingDecisionOutcome::ShadowOnly};

    if(!self.watchlist_member_ || self.watchlist_exit_required_ ||
       !self.execution_strategy_trade_id_ ||
       !self.execution_session_.open_position()) {
      const auto& intent = self.commit_strategy_entry(
       is_long, price, rule, true, evaluation_snapshot, context);
      sizing_decision.intent_id = intent.intent_id();
      sizing_decision.strategy_trade_id = intent.strategy_trade_id();
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }
    auto requested_order = std::optional<RequestedOrder>{};
    if(self.requested_order_preapproved_) {
      requested_order = *self.requested_order_preapproved_;
    } else {
      const auto sizing_request = self.create_pyramiding_entry_sizing_request(
       is_long, price, sizing_decision);
      requested_order =
       self.create_requested_order(sizing_request, sizing_decision);
    }
    if(self.entry_discovery_mode_ && requested_order) {
      if(!self.discovered_requested_order_) {
        self.discovered_requested_order_.emplace(
         self.active_strategy_index_.value_or(0),
         std::move(*requested_order),
         performance_snapshot,
         evaluation_snapshot.lookback() - self.active_snapshot_->lookback(),
         std::move(sizing_decision),
         self.position_sizing_decisions_.size(),
         self.entry_filter_decisions_.size());
      }
      return true;
    }
    const auto entry =
     requested_order
      ? self.admit_requested_order(*requested_order, sizing_decision)
      : std::nullopt;
    if(sizing_decision.outcome ==
       PositionSizingDecisionOutcome::MaximumCombinedLayers) {
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }
    const auto& intent = self.commit_strategy_entry(
     is_long, price, rule, true, evaluation_snapshot, context);
    sizing_decision.intent_id = intent.intent_id();
    sizing_decision.strategy_trade_id = intent.strategy_trade_id();
    if(!entry) {
      self.position_sizing_decisions_.push_back(std::move(sizing_decision));
      return true;
    }
    const auto fee = self.broker_.calculate_fee(*entry);
    self.execution_session_.entry_position(*entry, fee);
    ++self.executed_layer_count_;
    self.sync_execution_position_state();
    self.position_sizing_decisions_.push_back(std::move(sizing_decision));
    return true;
  }

  void execute_pending_entry(this BacktestRunner& self,
                             double price,
                             const std::array<EntrySignal, 2>& pending_entries,
                             const AssetSnapshot& evaluation_snapshot,
                             BacktestMethodContext context,
                             double current_drawdown_ratio,
                             std::optional<bool> closed_position_is_long)
  {
    if(pending_entries[0].triggered &&
       (!closed_position_is_long || !*closed_position_is_long) &&
       self.execute_entry_action(true,
                                 price,
                                 evaluation_snapshot,
                                 context,
                                 current_drawdown_ratio,
                                 pending_entries[0].calls)) {
      return;
    }
    if(pending_entries[1].triggered &&
       (!closed_position_is_long || *closed_position_is_long)) {
      self.execute_entry_action(false,
                                price,
                                evaluation_snapshot,
                                context,
                                current_drawdown_ratio,
                                pending_entries[1].calls);
    }
  }

  void execute_current_close_entry(this BacktestRunner& self,
                                   double price,
                                   const AssetSnapshot& snapshot,
                                   BacktestMethodContext context,
                                   double current_drawdown_ratio,
                                   std::optional<bool> closed_position_is_long)
  {
    const auto pending_entries = std::array{
     self.entry_signal_at(self.long_position_, 0, 3.0, snapshot, context),
     self.entry_signal_at(self.short_position_, 1, 3.0, snapshot, context)};
    self.execute_pending_entry(price,
                               pending_entries,
                               snapshot,
                               context,
                               current_drawdown_ratio,
                               closed_position_is_long);
  }

};

} // namespace pludux::backtest
