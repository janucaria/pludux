#pragma once

#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace pludux::backtest::test {

class SingleBacktest {
public:
  using CompiledStrategy = BacktestRunner::CompiledStrategy;

  SingleBacktest(const SingleBacktest&) = delete;
  auto operator=(const SingleBacktest&) -> SingleBacktest& = delete;

  SingleBacktest(const Asset& asset,
                 const Market& market,
                 const Broker& broker,
                 const Profile& profile,
                 std::vector<CompiledStrategy> strategies,
                 double capital,
                 std::shared_ptr<const ExternalAssetData> external_data = {},
                 double peak_equity = NAN)
  : SingleBacktest{asset,
                   market,
                   broker,
                   profile,
                   std::move(strategies),
                   capital,
                   peak_equity,
                   IntrabarPath::CandleDirection,
                   std::move(external_data)}
  {
  }

  SingleBacktest(const Asset& asset,
                 const Market& market,
                 const Broker& broker,
                 const Profile& profile,
                 StrategyMethodRegistry series,
                 BacktestRunner::PositionRule long_rule,
                 BacktestRunner::PositionRule short_rule,
                 double capital,
                 IntrabarPath path = IntrabarPath::CandleDirection,
                 StrategyPerformanceConfig performance = {},
                 ErasedSeriesMethod<EntryFilterMethodContext> entry_filter =
                  BooleanMethod<true>{},
                 double peak_equity = NAN)
  : SingleBacktest{asset,
                   market,
                   broker,
                   profile,
                   {CompiledStrategy{std::move(series),
                                     std::move(long_rule),
                                     std::move(short_rule),
                                     std::move(performance),
                                     std::move(entry_filter)}},
                   capital,
                   peak_equity,
                   path,
                   {}}
  {
  }

  void run(this SingleBacktest& self,
           SeriesEvaluationResults& series,
           BacktestTimeline& timeline)
  {
    auto& result = self.results_.backtests()[0];
    std::swap(series, result.series_results(0));
    self.run(timeline);
    std::swap(series, result.series_results(0));
  }

  void run(this SingleBacktest& self,
           std::vector<SeriesEvaluationResults>& series,
           BacktestTimeline& timeline)
  {
    auto& result = self.results_.backtests()[0];
    std::swap(series, result.strategy_series_results());
    self.run(timeline);
    std::swap(series, result.strategy_series_results());
  }

  auto executed_layer_count(this const SingleBacktest& self) -> std::size_t
  {
    return self.layers_;
  }

private:
  using Rule = BacktestRunner::PositionRule;

  SingleBacktest(const Asset& asset,
                 const Market& market,
                 const Broker& broker,
                 const Profile& profile,
                 std::vector<CompiledStrategy> strategies,
                 double capital,
                 double peak_equity,
                 IntrabarPath path,
                 std::shared_ptr<const ExternalAssetData> external_data)
  : portfolio_{std::fmax(capital, peak_equity),
               std::numeric_limits<std::size_t>::max(),
               std::numeric_limits<std::size_t>::max(),
               make_runs(asset,
                         market,
                         broker,
                         profile,
                         std::move(strategies),
                         capital,
                         peak_equity,
                         std::move(external_data)),
               {},
               path}
  {
    portfolio_.initialize_results(results_);
    if(loss_asset_)
      portfolio_.run_batch(results_, 2);
  }

  auto make_runs(this SingleBacktest& self,
                 const Asset& asset,
                 const Market& market,
                 const Broker& broker,
                 const Profile& profile,
                 std::vector<CompiledStrategy> strategies,
                 double capital,
                 double peak_equity,
                 std::shared_ptr<const ExternalAssetData> external_data)
   -> std::vector<PortfolioRunner::BacktestRun>
  {
    auto runs = std::vector<PortfolioRunner::BacktestRun>{};
    runs.emplace_back(SystemStoreHandle{0, 0},
                      AssetStoreHandle{0, 0},
                      BacktestRunner{asset,
                                     market,
                                     broker,
                                     profile,
                                     std::move(strategies),
                                     capital,
                                     std::move(external_data)});
    // Establish the peak and drawdown with a closed trade before the tested asset starts.
    if(peak_equity > capital) {
      const auto entry = peak_equity - capital + 1.0;
      self.loss_asset_.emplace("Prior loss",
                               AssetHistory{{"Datetime", {-1.0, 0.0}},
                                            {"Open", {entry, 1.0}},
                                            {"High", {entry, 1.0}},
                                            {"Low", {entry, 1.0}},
                                            {"Close", {entry, 1.0}},
                                            {"Volume", {0.0, 0.0}}});
      auto exits = std::vector<Rule::SignalExitRule>{};
      exits.emplace_back(true,
                         EqualMethod{CloseMethod{}, ValueMethod{1.0}},
                         Rule::SignalOrder{CloseMethod{}, 0},
                         1.0);
      auto loss_strategy =
       CompiledStrategy{{},
                        Rule{GreaterThanMethod{CloseMethod{}, ValueMethod{1.0}},
                             std::move(exits),
                             BooleanMethod<false>{},
                             1,
                             0,
                             ValueMethod{1.0},
                             {},
                             Rule::SignalOrder{CloseMethod{}, 0}},
                        Rule{}};
      auto loss_profile = Profile{
       "Prior loss", PositionSizingNode{FixedQuantityPositionSizing{1}}};
      runs.emplace_back(SystemStoreHandle{1, 0},
                        AssetStoreHandle{1, 0},
                        BacktestRunner{*self.loss_asset_,
                                       self.loss_market_,
                                       self.loss_broker_,
                                       loss_profile,
                                       {std::move(loss_strategy)},
                                       peak_equity});
    }
    return runs;
  }

  void run(this SingleBacktest& self, BacktestTimeline& timeline)
  {
    auto& result = self.results_.backtests()[0];
    std::swap(timeline, result.timeline());
    const auto index = result.timeline().size();
    self.portfolio_.run_batch(self.results_, 1);
    std::swap(timeline, result.timeline());
    if(timeline.size() == index)
      return;
    for(const auto& event : timeline.trade_events(index)) {
      if(event.is_entry())
        self.layers_ = 1;
      else if(event.is_scale_in())
        ++self.layers_;
    }
    if(!timeline.open_position(index))
      self.layers_ = 0;
  }

  std::optional<Asset> loss_asset_;
  Market loss_market_{"Prior loss", 0.0, 0.0};
  Broker loss_broker_{"Prior loss"};
  PortfolioRunner portfolio_;
  PortfolioResults results_;
  std::size_t layers_{};
};

} // namespace pludux::backtest::test
