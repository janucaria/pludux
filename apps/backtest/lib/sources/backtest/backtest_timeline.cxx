module;

#include <algorithm>
#include <ctime>
#include <optional>
#include <utility>
#include <vector>

export module pludux.backtest:backtest_timeline;

import :closed_trade;
import :open_position_snapshot;
import :position_sizing;
import :strategy_closed_position;
import :strategy_intent;
import :strategy_performance;
import :strategy_session;
import :trade_event;

export namespace pludux::backtest {

struct StrategyTimelineState {
  std::vector<StrategyIntent> strategy_intents{};
  std::vector<StrategyClosedPosition> strategy_closed_positions{};
  std::optional<StrategyOpenPositionSnapshot> strategy_open_position{};
  StrategyPerformanceSnapshot strategy_performance{};
  bool entry_filtered_position{};

  auto operator==(const StrategyTimelineState&) const noexcept
   -> bool = default;
};

class BacktestTimeline {
public:
  BacktestTimeline() = default;

  struct Row {
    double market_timestamp{};
    std::vector<TradeEvent> trade_events{};
    std::vector<ClosedTrade> closed_trades{};
    std::optional<OpenPositionSnapshot> open_position{};
    std::vector<PositionSizingDecision> position_sizing_decisions{};
    std::vector<StrategyTimelineState> strategy_states{};

    double capital{};
    double equity{};

    std::time_t cumulative_duration{};
    double cumulative_investment{};

    std::size_t profit_count{};
    double cumulative_profit{};

    std::size_t loss_count{};
    double cumulative_loss{};

    std::size_t break_even_count{};

    std::size_t open_trade_count{};
    double unrealized_pnl{};
    double unrealized_investment{};
    std::time_t unrealized_duration{};
  };

  auto operator==(const BacktestTimeline&) const noexcept -> bool = default;

  auto size(this const BacktestTimeline& self) noexcept -> std::size_t
  {
    return self.capitals_.size();
  }

  auto empty(this const BacktestTimeline& self) noexcept -> bool
  {
    return self.capitals_.empty();
  }

  void clear(this BacktestTimeline& self) noexcept
  {
    self.market_timestamps_.clear();
    self.trade_events_.clear();
    self.closed_trades_.clear();
    self.open_positions_.clear();
    self.position_sizing_decisions_.clear();
    self.strategy_states_.clear();
    self.capitals_.clear();
    self.equities_.clear();
    self.sum_of_durations_.clear();
    self.cumulative_investments_.clear();
    self.profit_counts_.clear();
    self.cumulative_profits_.clear();
    self.loss_counts_.clear();
    self.cumulative_losses_.clear();
    self.break_even_counts_.clear();
    self.open_trade_counts_.clear();
    self.unrealized_pnls_.clear();
    self.unrealized_investments_.clear();
    self.unrealized_durations_.clear();
    self.current_winning_streak_ = 0;
    self.current_losing_streak_ = 0;
    self.maximum_winning_streak_ = 0;
    self.maximum_losing_streak_ = 0;
  }

  void reserve(this BacktestTimeline& self, std::size_t size)
  {
    self.market_timestamps_.reserve(size);
    self.trade_events_.reserve(size);
    self.closed_trades_.reserve(size);
    self.open_positions_.reserve(size);
    self.position_sizing_decisions_.reserve(size);
    self.strategy_states_.reserve(size);
    self.capitals_.reserve(size);
    self.equities_.reserve(size);
    self.sum_of_durations_.reserve(size);
    self.cumulative_investments_.reserve(size);
    self.profit_counts_.reserve(size);
    self.cumulative_profits_.reserve(size);
    self.loss_counts_.reserve(size);
    self.cumulative_losses_.reserve(size);
    self.break_even_counts_.reserve(size);
    self.open_trade_counts_.reserve(size);
    self.unrealized_pnls_.reserve(size);
    self.unrealized_investments_.reserve(size);
    self.unrealized_durations_.reserve(size);
  }

  void append(this BacktestTimeline& self, Row row)
  {
    self.update_streaks(row.closed_trades);
    self.market_timestamps_.push_back(row.market_timestamp);
    self.trade_events_.push_back(std::move(row.trade_events));
    self.closed_trades_.push_back(std::move(row.closed_trades));
    self.open_positions_.push_back(std::move(row.open_position));
    self.position_sizing_decisions_.push_back(
     std::move(row.position_sizing_decisions));
    self.strategy_states_.push_back(std::move(row.strategy_states));
    self.capitals_.push_back(row.capital);
    self.equities_.push_back(row.equity);
    self.sum_of_durations_.push_back(row.cumulative_duration);
    self.cumulative_investments_.push_back(row.cumulative_investment);
    self.profit_counts_.push_back(row.profit_count);
    self.cumulative_profits_.push_back(row.cumulative_profit);
    self.loss_counts_.push_back(row.loss_count);
    self.cumulative_losses_.push_back(row.cumulative_loss);
    self.break_even_counts_.push_back(row.break_even_count);
    self.open_trade_counts_.push_back(row.open_trade_count);
    self.unrealized_pnls_.push_back(row.unrealized_pnl);
    self.unrealized_investments_.push_back(row.unrealized_investment);
    self.unrealized_durations_.push_back(row.unrealized_duration);
  }

  auto market_timestamp(this const BacktestTimeline& self,
                        std::size_t index) noexcept -> double
  {
    return self.market_timestamps_[index];
  }

  auto trade_events(this const BacktestTimeline& self,
                    std::size_t index) noexcept
   -> const std::vector<TradeEvent>&
  {
    return self.trade_events_[index];
  }

  auto closed_trades(this const BacktestTimeline& self,
                     std::size_t index) noexcept
   -> const std::vector<ClosedTrade>&
  {
    return self.closed_trades_[index];
  }

  auto open_position(this const BacktestTimeline& self,
                     std::size_t index) noexcept
   -> const std::optional<OpenPositionSnapshot>&
  {
    return self.open_positions_[index];
  }

  auto strategy_state(this const BacktestTimeline& self,
                      std::size_t timeline_index,
                      std::size_t strategy_index) -> const StrategyTimelineState&
  {
    return self.strategy_states_.at(timeline_index).at(strategy_index);
  }

  auto position_sizing_decisions(this const BacktestTimeline& self,
                                 std::size_t index) noexcept
   -> const std::vector<PositionSizingDecision>&
  {
    return self.position_sizing_decisions_[index];
  }

  auto capital(this const BacktestTimeline& self, std::size_t index) noexcept
   -> double
  {
    return self.capitals_[index];
  }

  auto cumulative_investments(this const BacktestTimeline& self,
                              std::size_t index) noexcept -> double
  {
    return self.cumulative_investments_[index];
  }

  auto trade_count(this const BacktestTimeline& self,
                   std::size_t index) noexcept -> std::size_t
  {
    return self.profit_count(index) + self.loss_count(index) +
           self.break_even_count(index);
  }

  auto open_trade_count(this const BacktestTimeline& self,
                        std::size_t index) noexcept -> std::size_t
  {
    return self.open_trade_counts_[index];
  }

  auto cumulative_pnls(this const BacktestTimeline& self,
                       std::size_t index) noexcept -> double
  {
    return self.cumulative_profits(index) + self.cumulative_losses(index);
  }

  auto cumulative_durations(this const BacktestTimeline& self,
                            std::size_t index) noexcept -> std::time_t
  {
    return self.sum_of_durations_[index];
  }

  auto profit_count(this const BacktestTimeline& self,
                    std::size_t index) noexcept -> std::size_t
  {
    return self.profit_counts_[index];
  }

  auto cumulative_profits(this const BacktestTimeline& self,
                          std::size_t index) noexcept -> double
  {
    return self.cumulative_profits_[index];
  }

  auto loss_count(this const BacktestTimeline& self, std::size_t index) noexcept
   -> std::size_t
  {
    return self.loss_counts_[index];
  }

  auto cumulative_losses(this const BacktestTimeline& self,
                         std::size_t index) noexcept -> double
  {
    return self.cumulative_losses_[index];
  }

  auto break_even_count(this const BacktestTimeline& self,
                        std::size_t index) noexcept -> std::size_t
  {
    return self.break_even_counts_[index];
  }

  auto current_winning_streak(this const BacktestTimeline& self) noexcept
   -> std::size_t
  {
    return self.current_winning_streak_;
  }

  auto current_losing_streak(this const BacktestTimeline& self) noexcept
   -> std::size_t
  {
    return self.current_losing_streak_;
  }

  auto maximum_winning_streak(this const BacktestTimeline& self) noexcept
   -> std::size_t
  {
    return self.maximum_winning_streak_;
  }

  auto maximum_losing_streak(this const BacktestTimeline& self) noexcept
   -> std::size_t
  {
    return self.maximum_losing_streak_;
  }

  auto unrealized_pnl(this const BacktestTimeline& self,
                      std::size_t index) noexcept -> double
  {
    return self.unrealized_pnls_[index];
  }

  auto unrealized_investment(this const BacktestTimeline& self,
                             std::size_t index) noexcept -> double
  {
    return self.unrealized_investments_[index];
  }

  auto unrealized_duration(this const BacktestTimeline& self,
                           std::size_t index) noexcept -> std::time_t
  {
    return self.unrealized_durations_[index];
  }

  auto equity(this const BacktestTimeline& self, std::size_t index) noexcept
   -> double
  {
    return self.equities_[index];
  }

  auto initial_capital(this const BacktestTimeline& self,
                       std::size_t index) noexcept -> double
  {
    return self.capital(index) - self.cumulative_pnls(index);
  }

private:
  void update_streaks(this BacktestTimeline& self,
                      const std::vector<ClosedTrade>& closed_trades) noexcept
  {
    for(const auto& trade : closed_trades) {
      const auto pnl = trade.pnl();
      if(pnl > 0.0) {
        ++self.current_winning_streak_;
        self.current_losing_streak_ = 0;
        self.maximum_winning_streak_ =
         std::max(self.maximum_winning_streak_, self.current_winning_streak_);
      } else if(pnl < 0.0) {
        self.current_winning_streak_ = 0;
        ++self.current_losing_streak_;
        self.maximum_losing_streak_ =
         std::max(self.maximum_losing_streak_, self.current_losing_streak_);
      } else {
        self.current_winning_streak_ = 0;
        self.current_losing_streak_ = 0;
      }
    }
  }

  std::vector<double> market_timestamps_;
  std::vector<std::vector<TradeEvent>> trade_events_;
  std::vector<std::vector<ClosedTrade>> closed_trades_;
  std::vector<std::optional<OpenPositionSnapshot>> open_positions_;
  std::vector<std::vector<PositionSizingDecision>> position_sizing_decisions_;
  std::vector<std::vector<StrategyTimelineState>> strategy_states_;

  std::vector<double> capitals_;
  std::vector<double> equities_;

  std::vector<std::time_t> sum_of_durations_;
  std::vector<double> cumulative_investments_;

  std::vector<std::size_t> profit_counts_;
  std::vector<double> cumulative_profits_;

  std::vector<std::size_t> loss_counts_;
  std::vector<double> cumulative_losses_;

  std::vector<std::size_t> break_even_counts_;

  std::vector<std::size_t> open_trade_counts_;
  std::vector<double> unrealized_pnls_;
  std::vector<double> unrealized_investments_;
  std::vector<std::time_t> unrealized_durations_;

  std::size_t current_winning_streak_{};
  std::size_t current_losing_streak_{};
  std::size_t maximum_winning_streak_{};
  std::size_t maximum_losing_streak_{};
};

} // namespace pludux::backtest
