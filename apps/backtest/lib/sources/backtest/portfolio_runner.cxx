module;

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <limits>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <utility>
#include <vector>

export module pludux.backtest:portfolio_runner;

import pludux;

import :backtest_runner;
import :execution_model;
import :portfolio;
import :portfolio_results;
import :requested_order_method_context;
import :store_handle;
import :watchlist;

export namespace pludux::backtest {

class PortfolioRunner {
public:
  struct WatchlistBinding {
    SystemStoreHandle system_handle;
    Watchlist watchlist;
  };

  class BacktestRun {
  public:
    BacktestRun(SystemStoreHandle system_handle,
                AssetStoreHandle asset_handle,
                BacktestRunner runner)
      : key_{system_handle, asset_handle}
    , runner_{std::move(runner)}
    {
    }

    auto key(this const BacktestRun& self) noexcept -> BacktestRunKey
    {
      return self.key_;
    }

    auto runner(this BacktestRun& self) noexcept -> BacktestRunner&
    {
      return self.runner_;
    }

    auto runner(this const BacktestRun& self) noexcept -> const BacktestRunner&
    {
      return self.runner_;
    }

  private:
    BacktestRunKey key_;
    BacktestRunner runner_;
  };

  PortfolioRunner(double initial_capital,
                  std::size_t maximum_open_trades,
                  std::size_t maximum_combined_layers,
                  std::vector<BacktestRun> backtests,
                  std::vector<PortfolioEntryComparator> entry_comparators = {},
                  IntrabarPath intrabar_path = IntrabarPath::CandleDirection,
                  std::vector<WatchlistBinding> watchlists = {})
  : initial_capital_{initial_capital}
  , account_{initial_capital, 0.0, initial_capital, initial_capital}
  , maximum_open_trades_{maximum_open_trades}
  , maximum_combined_layers_{maximum_combined_layers}
  , backtests_{std::move(backtests)}
  , intrabar_path_{intrabar_path}
  {
    if(!std::isfinite(initial_capital) || initial_capital < 0.0) {
      throw std::invalid_argument{
       "Portfolio initial capital must be finite and non-negative"};
    }
    auto conversion_context = NodeToErasedMethodContext{};
    entry_comparators_.reserve(entry_comparators.size());
    for(const auto& comparator : entry_comparators) {
      entry_comparators_.push_back(
       EntryComparator{comparator.order(),
                       node_to_erased_method<RequestedOrderMethodContext>(
                        comparator.expression(), conversion_context)});
    }
    needs_open_market_ = std::ranges::any_of(backtests_, [](const auto& run) {
      return run.runner().needs_open_market();
    });
    uses_intrabar_orders_ =
     std::ranges::any_of(backtests_, [](const auto& run) {
       return run.runner().uses_intrabar_orders();
     });
    self_validate_assets();
    initialize_watchlists(std::move(watchlists));
    total_timestamps_ = collect_timestamps().size();
  }

  auto is_failed(this const PortfolioRunner& self) noexcept -> bool
  {
    return self.is_failed_;
  }

  void is_failed(this PortfolioRunner& self, bool value) noexcept
  {
    self.is_failed_ = value;
  }

  auto total_timestamps(this const PortfolioRunner& self) noexcept
   -> std::size_t
  {
    return self.total_timestamps_;
  }

  void initialize_results(this const PortfolioRunner& self,
                          PortfolioResults& results)
  {
    if(!results.backtests().empty()) {
      return;
    }
    results.backtests().reserve(self.backtests_.size());
    for(const auto& backtest : self.backtests_) {
        results.backtests().emplace_back(backtest.key().system_handle,
                                       backtest.key().asset_handle,
                                       BacktestTimeline{},
                                       backtest.runner().strategy_count());
    }
    results.timeline().reserve(self.total_timestamps_);
  }

  void run(this PortfolioRunner& self, PortfolioResults& results)
  {
    if(self.is_failed_) {
      return;
    }
    self.initialize_results(results);

    auto next_timestamp = std::numeric_limits<double>::infinity();
    for(auto index = std::size_t{}; index < self.backtests_.size(); ++index) {
      const auto& asset = self.backtests_[index].runner().asset();
      const auto& backtest_result = results.backtests()[index];
      if(backtest_result.timeline().size() >= asset.size()) {
        continue;
      }
      const auto snapshot =
       asset.get_snapshot(backtest_result.timeline().size());
      next_timestamp = std::min(next_timestamp, snapshot.datetime());
    }
    if(next_timestamp == std::numeric_limits<double>::infinity()) {
      return;
    }

    self.apply_watchlist_events(next_timestamp);
    auto active = std::vector<std::size_t>{};
    for(auto index = std::size_t{}; index < self.backtests_.size(); ++index) {
      const auto& backtest = self.backtests_[index];
      const auto& result = results.backtests()[index];
      const auto& asset = backtest.runner().asset();
      if(result.timeline().size() >= asset.size()) {
        continue;
      }
      const auto snapshot = asset.get_snapshot(result.timeline().size());
      if(snapshot.datetime() == next_timestamp) {
        active.push_back(index);
      }
    }
    const auto forced_exit = std::ranges::any_of(active, [&](auto index) {
      return self.backtests_[index].runner().watchlist_exit_required();
    });
    const auto mark_at_open =
     self.needs_open_market_ || self.uses_intrabar_orders_ || forced_exit;
    std::erase_if(active, [&](auto index) {
      auto& runner = self.backtests_[index].runner();
      if(!mark_at_open)
        self.sync_backtest(runner);
      return !runner.begin_bar(results.backtests()[index].timeline(),
                               mark_at_open);
    });

    std::vector<PortfolioEventRef> events;
    const auto record_events = [&](std::size_t index, std::size_t first) {
      const auto count = self.backtests_[index].runner().current_bar_event_count();
      const auto bar = results.backtests()[index].timeline().size();
      for(auto event = first; event < count; ++event) {
        events.push_back({index, bar, event});
      }
    };
    const auto run_exit_phase = [&](auto action, bool update_peak = true) {
      for(const auto index : active) {
        auto& runner = self.backtests_[index].runner();
        self.sync_backtest(runner, update_peak);
        const auto capital_before = self.account_.capital();
        const auto first = runner.current_bar_event_count();
        action(runner, results.backtests()[index]);
        record_events(index, first);
        runner.settle_portfolio_account();
        self.account_.capital(
         self.account_.capital() +
         (runner.account_state().capital() - capital_before));
        self.refresh_unrealized();
      }
    };
    const auto run_entry_phase = [&](auto discover) {
      auto requested_orders = std::vector<RankedRequestedOrder>{};
      requested_orders.reserve(active.size());
      for(const auto index : active) {
        auto& runner = self.backtests_[index].runner();
        self.sync_backtest(runner);
        auto& result = results.backtests()[index];
        const auto first = runner.current_bar_event_count();
        auto requested_order = discover(runner, result);
        record_events(index, first);
        if(requested_order) {
          auto scores = std::vector<double>{};
          scores.reserve(self.entry_comparators_.size());
          for(const auto& comparator : self.entry_comparators_) {
            scores.push_back(runner.evaluate_requested_order(
             *requested_order, comparator.method));
          }
          requested_orders.push_back(RankedRequestedOrder{
           index, std::move(*requested_order), std::move(scores)});
        }
      }
      std::stable_sort(requested_orders.begin(),
                       requested_orders.end(),
                       [&](const auto& lhs, const auto& rhs) {
                         return self.requested_order_precedes(lhs, rhs);
                       });
      for(const auto& requested_order : requested_orders) {
        auto& runner = self.backtests_[requested_order.backtest_index].runner();
        auto& result = results.backtests()[requested_order.backtest_index];
        self.sync_backtest(runner);
        const auto first = runner.current_bar_event_count();
        runner.execute_requested_order(requested_order.action,
                                        result.strategy_series_results());
        record_events(requested_order.backtest_index, first);
        self.refresh_unrealized();
      }
    };

    if(forced_exit) {
      run_exit_phase([](BacktestRunner& runner, BacktestResults&) {
        runner.run_watchlist_exit(false);
      });
    }
    run_exit_phase([&](BacktestRunner& runner, BacktestResults&) {
      runner.run_open_exits();
    });
    const auto run_touch_exits = [&](double progress,
                                     bool include_open = false) {
      run_exit_phase(
       [&](BacktestRunner& runner, BacktestResults& results) {
         runner.run_touch_exits(progress,
                                runner.current_market_price(),
                                self.intrabar_path_,
                                results.strategy_series_results(),
                                include_open);
       },
       false);
    };
    if(self.uses_intrabar_orders_) {
      for(const auto index : active) {
        auto& runner = self.backtests_[index].runner();
        self.sync_backtest(runner);
        runner.prepare_signal_candidates(
         results.backtests()[index].strategy_series_results(),
         self.intrabar_path_);
      }
    }
    run_touch_exits(0.0, true);
    run_entry_phase([](BacktestRunner& runner, BacktestResults& result) {
      return runner.discover_open_requested_order(
        result.strategy_series_results());
    });
    if(!self.uses_intrabar_orders_) {
      run_exit_phase([&self](BacktestRunner& runner, BacktestResults&) {
        runner.run_intrabar(self.intrabar_path_);
      });
    } else {
      const auto after_entries = [&](double progress) {
        run_exit_phase(
         [](BacktestRunner& runner, BacktestResults&) {
           const auto price = runner.current_market_price();
           runner.run_intrabar_segment(price, price);
         },
         false);
        for(const auto index : active) {
          auto& runner = self.backtests_[index].runner();
          self.sync_backtest(runner);
          runner.prepare_position_candidates(
           results.backtests()[index].strategy_series_results(),
           self.intrabar_path_,
           progress);
        }
        run_touch_exits(progress);
        run_entry_phase([&](BacktestRunner& runner, BacktestResults& result) {
          return runner.discover_touch_requested_order(
           result.strategy_series_results(), progress, false);
        });
      };
      after_entries(0.0);
      auto previous = 0.0;
      while(previous < 3.0) {
        auto progress = std::floor(previous) + 1.0;
        for(const auto index : active) {
          progress = self.backtests_[index].runner().next_signal_checkpoint(
           previous, progress);
        }
        run_exit_phase(
         [&](BacktestRunner& runner, BacktestResults&) {
           runner.run_intrabar_segment(
            runner.current_market_price(),
            runner.price_at_progress(self.intrabar_path_, progress));
         },
         false);
        for(const auto index : active) {
          auto& runner = self.backtests_[index].runner();
          runner.mark_bar_price(
           runner.price_at_progress(self.intrabar_path_, progress));
        }
        self.refresh_unrealized();
        self.account_.update_peak_to_current_equity();
        if(progress < 3.0) {
          run_touch_exits(progress);
          run_entry_phase([&](BacktestRunner& runner, BacktestResults& result) {
            return runner.discover_touch_requested_order(
             result.strategy_series_results(), progress);
          });
          after_entries(progress);
        }
        previous = progress;
      }
    }
    if(mark_at_open) {
      for(const auto index : active)
        self.backtests_[index].runner().mark_bar_close();
    }
    if(forced_exit) {
      run_exit_phase([](BacktestRunner& runner, BacktestResults&) {
        runner.run_watchlist_exit(true);
      });
    }
    run_exit_phase([](BacktestRunner& runner, BacktestResults& result) {
       runner.run_close_exits(result.strategy_series_results());
    });
    run_entry_phase([](BacktestRunner& runner, BacktestResults& result) {
      return runner.discover_close_requested_order(
        result.strategy_series_results());
    });
    for(const auto index : active) {
      auto& runner = self.backtests_[index].runner();
      auto& result = results.backtests()[index];
      self.sync_backtest(runner);
      runner.finish_bar(result.strategy_series_results(), result.timeline());
      self.refresh_unrealized();
    }

    self.refresh_unrealized();
    self.account_.update_peak_to_current_equity();
    const auto drawdown = self.account_.drawdown();
    self.max_drawdown_ = std::max(self.max_drawdown_, drawdown);
    const auto reserved = self.reserved_notional();
    const auto net = self.net_exposure();
    auto fresh_count = std::size_t{};
    auto stale_count = std::size_t{};
    auto unavailable_count = std::size_t{};
    for(const auto& backtest : results.backtests()) {
      if(backtest.timeline().empty()) {
        ++unavailable_count;
      } else if(backtest.timeline().market_timestamp(
                 backtest.timeline().size() - 1) == next_timestamp) {
        ++fresh_count;
      } else {
        ++stale_count;
      }
    }
    results.timeline().append(PortfolioTimeline::Row{
     .timestamp = next_timestamp,
     .capital = self.account_.capital(),
     .available_capital = std::max(self.account_.capital() - reserved, 0.0),
     .equity = self.account_.equity(),
     .peak_equity = self.account_.peak_equity(),
     .drawdown = drawdown,
     .max_drawdown = self.max_drawdown_,
     .realized_pnl = self.account_.capital() - self.initial_capital_,
     .unrealized_pnl = self.account_.unrealized_pnl(),
     .reserved_notional = reserved,
     .gross_exposure = reserved,
     .net_exposure = net,
     .open_position_count = self.open_position_count(),
     .fresh_backtest_count = fresh_count,
     .stale_backtest_count = stale_count,
     .unavailable_backtest_count = unavailable_count});
    results.append_events(events);
  }

  auto run_batch(this PortfolioRunner& self,
                 PortfolioResults& results,
                 std::size_t maximum_timestamps) -> std::size_t
  {
    auto processed = std::size_t{};
    while(processed < maximum_timestamps) {
      const auto timeline_size = results.timeline().size();
      self.run(results);
      if(results.timeline().size() == timeline_size) {
        break;
      }
      ++processed;
    }
    return processed;
  }

private:
  struct EntryComparator {
    PortfolioEntryComparatorOrder order;
    ComparatorMethod method;
  };

  struct RankedRequestedOrder {
    std::size_t backtest_index;
    BacktestRunner::RequestedOrderAction action;
    std::vector<double> scores;
  };

  struct WatchlistState {
    Watchlist watchlist;
    std::vector<AssetStoreHandle> members;
    std::vector<std::size_t> run_indices;
    std::size_t next_event{};
  };

  double initial_capital_{};
  BacktestAccountState account_;
  std::size_t maximum_open_trades_{};
  std::size_t maximum_combined_layers_{};
  std::vector<BacktestRun> backtests_;
  IntrabarPath intrabar_path_;
  std::vector<EntryComparator> entry_comparators_;
  std::vector<WatchlistState> watchlists_;
  std::vector<std::pair<std::size_t, std::size_t>> entry_priorities_;
  double max_drawdown_{};
  std::size_t total_timestamps_{};
  bool is_failed_{};
  bool needs_open_market_{};
  bool uses_intrabar_orders_{};

  auto requested_order_precedes(this const PortfolioRunner& self,
                                const RankedRequestedOrder& lhs,
                                const RankedRequestedOrder& rhs) noexcept
   -> bool
  {
    for(auto index = std::size_t{}; index < self.entry_comparators_.size();
        ++index) {
      const auto lhs_finite = std::isfinite(lhs.scores[index]);
      const auto rhs_finite = std::isfinite(rhs.scores[index]);
      if(lhs_finite != rhs_finite) {
        return lhs_finite;
      }
      if(!lhs_finite || lhs.scores[index] == rhs.scores[index]) {
        continue;
      }
      if(self.entry_comparators_[index].order ==
         PortfolioEntryComparatorOrder::HigherFirst) {
        return lhs.scores[index] > rhs.scores[index];
      }
      return lhs.scores[index] < rhs.scores[index];
    }
    if(self.entry_priorities_.empty()) {
      return lhs.backtest_index < rhs.backtest_index;
    }
    return self.entry_priorities_[lhs.backtest_index] <
           self.entry_priorities_[rhs.backtest_index];
  }

  void initialize_watchlists(this PortfolioRunner& self,
                              std::vector<WatchlistBinding> bindings)
  {
    if(bindings.empty()) {
      return;
    }
    auto systems = std::vector<SystemStoreHandle>{};
    for(std::size_t index = 0; index < self.backtests_.size(); ++index) {
      const auto handle = self.backtests_[index].key().system_handle;
      const auto system = std::ranges::find(systems, handle);
      const auto system_index = std::size_t(system - systems.begin());
      if(system == systems.end()) {
        systems.push_back(handle);
      }
      self.entry_priorities_.emplace_back(system_index, index);
    }
    for(auto& binding : bindings) {
      auto members = binding.watchlist.asset_handles();
      auto& state = self.watchlists_.emplace_back(
       WatchlistState{std::move(binding.watchlist), std::move(members), {}});
      for(std::size_t index = 0; index < self.backtests_.size(); ++index) {
        if(self.backtests_[index].key().system_handle == binding.system_handle) {
          state.run_indices.push_back(index);
        }
      }
      self.refresh_watchlist_membership(state);
    }
  }

  void refresh_watchlist_membership(this PortfolioRunner& self,
                                    const WatchlistState& state)
  {
    for(const auto index : state.run_indices) {
      auto& backtest = self.backtests_[index];
      const auto member = std::ranges::find(state.members,
                                            backtest.key().asset_handle);
      backtest.runner().watchlist_member(member != state.members.end());
      self.entry_priorities_[index].second =
       std::size_t(member - state.members.begin());
    }
  }

  void apply_watchlist_events(this PortfolioRunner& self, double datetime)
  {
    for(auto& state : self.watchlists_) {
      const auto first_event = state.next_event;
      const auto& events = state.watchlist.events();
      while(state.next_event < events.size() &&
            events[state.next_event].datetime <= datetime) {
        const auto& event = events[state.next_event++];
        if(event.action == WatchlistEventAction::Add) {
          state.members.push_back(event.asset_handle);
        } else {
          std::erase(state.members, event.asset_handle);
          for(const auto index : state.run_indices) {
            auto& backtest = self.backtests_[index];
            if(backtest.key().asset_handle == event.asset_handle) {
              backtest.runner().require_watchlist_exit();
            }
          }
        }
      }
      if(state.next_event != first_event) {
        self.refresh_watchlist_membership(state);
      }
    }
  }

  void self_validate_assets(this const PortfolioRunner& self)
  {
    for(const auto& backtest : self.backtests_) {
      const auto& asset = backtest.runner().asset();
      auto previous = -std::numeric_limits<double>::infinity();
      for(auto index = std::size_t{}; index < asset.size(); ++index) {
        const auto timestamp = asset.get_snapshot(index).datetime();
        if(!std::isfinite(timestamp) || timestamp <= previous) {
          throw std::invalid_argument{
           "Portfolio assets require finite, strictly increasing timestamps"};
        }
        previous = timestamp;
      }
    }
  }

  auto collect_timestamps(this const PortfolioRunner& self)
   -> std::vector<double>
  {
    auto timestamps = std::vector<double>{};
    for(const auto& backtest : self.backtests_) {
      const auto& asset = backtest.runner().asset();
      for(auto index = std::size_t{}; index < asset.size(); ++index) {
        timestamps.push_back(asset.get_snapshot(index).datetime());
      }
    }
    std::ranges::sort(timestamps);
    const auto last = std::ranges::unique(timestamps).begin();
    timestamps.erase(last, timestamps.end());
    return timestamps;
  }

  void refresh_unrealized(this PortfolioRunner& self) noexcept
  {
    auto unrealized = 0.0;
    for(const auto& backtest : self.backtests_) {
      unrealized += backtest.runner().unrealized_pnl();
    }
    self.account_.unrealized_pnl(unrealized);
  }

  void sync_backtest(this PortfolioRunner& self,
                     BacktestRunner& runner,
                     bool update_peak = true) noexcept
  {
    self.refresh_unrealized();
    if(update_peak) {
      self.account_.update_peak_to_current_equity();
    }
    runner.portfolio_account(self.account_, self.reserved_notional());
    runner.portfolio_open_trade_capacity_available(self.open_position_count() <
                                                   self.maximum_open_trades_);
    runner.portfolio_combined_layer_capacity_available(
     self.executed_layer_count() < self.maximum_combined_layers_);
  }

  auto reserved_notional(this const PortfolioRunner& self) noexcept -> double
  {
    auto result = 0.0;
    for(const auto& backtest : self.backtests_) {
      result += backtest.runner().reserved_notional();
    }
    return result;
  }

  auto net_exposure(this const PortfolioRunner& self) noexcept -> double
  {
    auto result = 0.0;
    for(const auto& backtest : self.backtests_) {
      result += backtest.runner().net_exposure();
    }
    return result;
  }

  auto open_position_count(this const PortfolioRunner& self) noexcept
   -> std::size_t
  {
    return static_cast<std::size_t>(
     std::ranges::count_if(self.backtests_, [](const BacktestRun& value) {
       return value.runner().has_open_position();
     }));
  }

  auto executed_layer_count(this const PortfolioRunner& self) noexcept
   -> std::size_t
  {
    auto result = std::size_t{};
    for(const auto& backtest : self.backtests_) {
      result += backtest.runner().executed_layer_count();
    }
    return result;
  }
};

} // namespace pludux::backtest
