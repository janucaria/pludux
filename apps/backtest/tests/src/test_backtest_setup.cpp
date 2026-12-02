#include <gtest/gtest.h>
#include <jsoncons/json.hpp>

#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

import pludux.backtest;
import pludux.backtest.workspace_io;

using namespace pludux;
using namespace pludux::backtest;

TEST(WorkspaceTest, RequiresUniqueNamesWithinEachResourceType)
{
  auto workspace = Workspace{};
  workspace.add_asset(Asset{"  BTC\t"});
  workspace.add_asset(Asset{"btc"});
  workspace.add_asset(Asset{" \t"});
  workspace.add_market(Market{"BTC"});

  const auto& handles = workspace.get_asset_handles();
  ASSERT_EQ(handles.size(), 3u);
  EXPECT_EQ(workspace.get_asset(handles[0]).name(), "BTC");
  EXPECT_EQ(workspace.get_asset(handles[1]).name(), "btc");
  EXPECT_EQ(workspace.get_asset(handles[2]).name(), "Unnamed");
  EXPECT_THROW(workspace.add_asset(Asset{" BTC"}), std::invalid_argument);
  EXPECT_THROW(workspace.add_asset(Asset{}), std::invalid_argument);
  EXPECT_THROW(workspace.update_asset(handles[1], Asset{"BTC "}),
               std::invalid_argument);
  EXPECT_EQ(handles.size(), 3u);
  EXPECT_EQ(workspace.get_asset(handles[1]).name(), "btc");

  const auto watchlist = workspace.add_watchlist(Watchlist{"Crypto", handles});
  ASSERT_TRUE(watchlist);
  EXPECT_TRUE(workspace.update_asset(handles[0], Asset{" BTC "}));
  EXPECT_TRUE(workspace.update_asset(handles[0], Asset{"Bitcoin"}));
  EXPECT_EQ(workspace.get_asset(handles[0]).name(), "Bitcoin");
  EXPECT_EQ(workspace.get_watchlist(*watchlist).asset_handles(), handles);
}

TEST(WorkspaceTest, SelectsFirstAvailableCopyName)
{
  auto workspace = Workspace{};
  for(const auto* name :
      {"Breakout Copy", "Breakout Copy 2", "Breakout Copy 4"}) {
    auto strategy = Strategy{};
    strategy.name(name);
    workspace.add_strategy(std::move(strategy));
  }

  EXPECT_EQ(workspace.copy_resource_name<StrategyStoreHandle>(" Breakout "),
            "Breakout Copy 3");
  EXPECT_EQ(workspace.copy_resource_name<ProfileStoreHandle>("Breakout"),
            "Breakout Copy");
}

TEST(WorkspaceTest, RejectsAssetEditsAndImportsWithAnAmbiguousName)
{
  auto workspace = Workspace{};
  workspace.add_asset(Asset{"A"});
  workspace.add_asset(Asset{"B"});
  const auto second = workspace.get_asset_handles().back();
  workspace.store().get_asset(second).name("A");

  auto replacement = Asset{"A", {{"Close", {12}}}};
  EXPECT_THROW(workspace.update_asset(second, replacement), std::invalid_argument);
  EXPECT_THROW(workspace.import_asset(replacement), std::invalid_argument);
  for(const auto handle : workspace.get_asset_handles()) {
    EXPECT_TRUE(workspace.get_asset(handle).history().field_data().empty());
  }

  replacement.name("B");
  ASSERT_TRUE(workspace.update_asset(second, replacement));
  EXPECT_EQ(workspace.get_asset(second).name(), "B");
}

TEST(WorkspaceTest, LoadsAndRunsWithoutGuiState)
{
  auto workspace = Workspace{};
  auto asset = Asset{"Test"};
  auto candles = std::istringstream{
   "Date,Open,High,Low,Close,Volume\n1,10,12,9,11,100\n2,11,13,10,12,200\n"};
  update_asset_from_csv(asset, candles);
  workspace.add_asset(std::move(asset));
  workspace.add_market(Market{"Test"});
  workspace.add_broker(Broker{"Test"});
  workspace.add_profile(Profile{});
  workspace.add_strategy(Strategy{});
  const auto watchlist =
   workspace.add_watchlist(Watchlist{"Test", workspace.get_asset_handles()});
  ASSERT_TRUE(watchlist);
  const auto system = workspace.add_system(
   System{"Test",
          *watchlist,
          workspace.get_profile_handles().front(),
          {},
          StrategySetup{workspace.get_strategy_handles().front()}});
  ASSERT_TRUE(system);
  const auto portfolio =
   workspace.add_portfolio(Portfolio{"Test",
                                     1'000.0,
                                     workspace.get_market_handles().front(),
                                     workspace.get_broker_handles().front(),
                                     10,
                                     10,
                                     {},
                                     {*system}});
  ASSERT_TRUE(portfolio);

  auto original_runner = workspace.make_portfolio_runner(*portfolio);
  ASSERT_TRUE(original_runner);
  auto& original_results =
   workspace.store().get_or_create_portfolio_results(*portfolio);
  ASSERT_EQ(original_runner->run_batch(original_results, 3), 2u);

  auto stream = std::stringstream{};
  save_workspace_json(stream, workspace);
  const auto loaded = load_workspace_json(stream);
  EXPECT_FALSE(loaded.view_state);
  ASSERT_EQ(loaded.workspace.get_portfolio_handles(),
            workspace.get_portfolio_handles());

  auto runner = loaded.workspace.make_portfolio_runner(*portfolio);
  ASSERT_TRUE(runner);
  auto results = PortfolioResults{};
  ASSERT_EQ(runner->run_batch(results, 3), 2u);
  EXPECT_EQ(results.timeline(), original_results.timeline());
  ASSERT_EQ(results.timeline().size(), 2u);
  EXPECT_DOUBLE_EQ(results.timeline().row(0).timestamp, 1.0);
  EXPECT_DOUBLE_EQ(results.timeline().row(1).timestamp, 2.0);
  EXPECT_DOUBLE_EQ(results.timeline().row(1).equity, 1'000.0);
}

TEST(WorkspaceTest, PreservesOpaqueViewStateWhenSavingAWorkspaceFile)
{
  const auto view = jsoncons::ojson::parse(R"({"futureView":{"zoom":2}})");
  auto original = std::stringstream{};
  save_workspace_json(original, Workspace{}, view);
  auto file = load_workspace_json(original);
  file.workspace.add_market(Market{"Added without the GUI"});

  auto saved = std::stringstream{};
  save_workspace_json(saved, file);
  const auto reopened = load_workspace_json(saved);
  ASSERT_TRUE(reopened.view_state);
  EXPECT_EQ(*reopened.view_state, view);
  EXPECT_EQ(reopened.workspace.get_market_handles().size(), 1u);
}

TEST(StrategySetupTest, DefaultsToIncompleteConfiguration)
{
  const auto system = System{};
  EXPECT_EQ(system.profile_handle(), ProfileStoreHandle{});
  EXPECT_EQ(system.main_setup().strategy_handle(), StrategyStoreHandle{});
  EXPECT_TRUE(system.main_setup().inputs().empty());
  EXPECT_NE(node_cast<TrueNode>(system.main_setup().entry_filter()), nullptr);
  EXPECT_EQ(system.strategy_performance(), StrategyPerformanceConfig{});
  EXPECT_EQ(SystemAlternateStrategy{}.activation(),
            AlternateStrategyActivation::Always);
}

TEST(SystemTest,
     MainAndAlternateUseSameStrategyWithIndependentOverridesAndOneProfile)
{
  const auto strategy = StrategyStoreHandle{1, 2};
  const auto profile = ProfileStoreHandle{3, 4};
  const auto input = [](double period) {
    return NumericInputNode{
     "Period", NumericInputNode::ValueRepresentation::UnsignedInteger, period};
  };
  const auto main = StrategySetup{strategy, {input(20.0)}, FalseNode{}};
  const auto alternate = SystemAlternateStrategy{
   StrategySetup{strategy, {input(55.0)}},
   AlternateStrategyActivation::Failsafe};
  const auto other =
   SystemAlternateStrategy{StrategySetup{StrategyStoreHandle{7, 1}}};
  const auto system = System{"Breakout",
                             WatchlistStoreHandle{8, 1},
                             profile,
                             {},
                             main,
                             {alternate, other}};

  EXPECT_EQ(system.profile_handle(), profile);
  EXPECT_EQ(system.strategy_count(), 3U);
  EXPECT_EQ(system.main_setup(), main);
  EXPECT_EQ(system.strategy_setup(1), alternate.setup());
  EXPECT_EQ(system.strategy_setup(2), other.setup());
  EXPECT_EQ(system.alternate_strategies().front().activation(),
            AlternateStrategyActivation::Failsafe);
  EXPECT_EQ(system.strategy_setup(0).strategy_handle(),
            system.strategy_setup(1).strategy_handle());
  EXPECT_DOUBLE_EQ(system.strategy_setup(0).inputs().front().value(), 20.0);
  EXPECT_DOUBLE_EQ(system.strategy_setup(1).inputs().front().value(), 55.0);
  EXPECT_NE(node_cast<FalseNode>(system.strategy_setup(0).entry_filter()),
            nullptr);
  EXPECT_NE(node_cast<TrueNode>(system.strategy_setup(1).entry_filter()),
            nullptr);
}

TEST(SystemTest, RuleEquivalenceIncludesSetupFieldsAndSharedPolicy)
{
  const auto profile = ProfileStoreHandle{1, 2};
  const auto performance =
   StrategyPerformanceConfig{StrategyPerformanceHistoryPolicy{
    StrategyPerformanceHistoryMode::RollingWindow, 25, 0.99}};
  const auto original = System{"Trend",
                               WatchlistStoreHandle{7, 1},
                               profile,
                               performance,
                               StrategySetup{StrategyStoreHandle{2, 1}},
                               {SystemAlternateStrategy{}}};
  EXPECT_EQ(original.strategy_performance(), performance);
  auto changed = original;
  changed.name("Renamed");
  EXPECT_NE(original, changed);
  EXPECT_TRUE(original.equivalent_rules(changed));

  changed = original;
  changed.profile_handle(ProfileStoreHandle{3, 4});
  EXPECT_FALSE(original.equivalent_rules(changed));
  changed = original;
  changed.strategy_performance(StrategyPerformanceConfig{});
  EXPECT_FALSE(original.equivalent_rules(changed));
  changed = original;
  changed.alternate_strategies().front().activation(
   AlternateStrategyActivation::Failsafe);
  EXPECT_FALSE(original.equivalent_rules(changed));
  changed = original;
  auto main = original.main_setup();
  main.inputs({NumericInputNode{
   "Period", NumericInputNode::ValueRepresentation::UnsignedInteger, 55.0}});
  changed.main_setup() = main;
  EXPECT_FALSE(original.equivalent_rules(changed));
  changed = original;
  main = original.main_setup();
  main.entry_filter(FalseNode{});
  changed.main_setup() = main;
  EXPECT_FALSE(original.equivalent_rules(changed));
}

TEST(StrategyTest, StoresReusableTradingRulesAndRejectsInvalidHandles)
{
  auto store = Store{};
  const auto invalid = StrategyStoreHandle{};
  auto resolver = StoreDataResolver<Strategy, StrategyStoreHandle>{};
  auto strategies = std::vector<Strategy>{};

  EXPECT_FALSE(invalid.valid());
  EXPECT_FALSE(resolver.add(strategies, invalid, Strategy{}));
  EXPECT_EQ(store.get_strategy_if_present(invalid), nullptr);
  EXPECT_FALSE(store.remove_strategy(invalid));

  auto strategy = Strategy{};
  strategy.name("Trend");
  const auto handle = store.add_strategy(strategy);
  ASSERT_TRUE(handle.has_value());
  EXPECT_EQ(*handle, (StrategyStoreHandle{0, 0}));
  ASSERT_NE(store.get_strategy_if_present(*handle), nullptr);
  EXPECT_EQ(store.get_strategy(*handle), strategy);
  strategy.name("Revised");
  EXPECT_TRUE(store.update_strategy(*handle, strategy));
  EXPECT_EQ(store.get_strategy(*handle).name(), "Revised");
  EXPECT_TRUE(store.remove_strategy(*handle));
  EXPECT_EQ(store.get_strategy_if_present(*handle), nullptr);
}

TEST(StoreDataResolverTest, RetiresSlotsBeforeGenerationWrap)
{
  auto resolver = StoreDataResolver<Strategy, StrategyStoreHandle>{};
  auto strategies = std::vector<Strategy>{};
  const auto exhausted =
   StrategyStoreHandle{0, std::numeric_limits<StoreGeneration>::max()};
  ASSERT_TRUE(resolver.add(strategies, exhausted, Strategy{}));
  ASSERT_TRUE(resolver.remove(strategies, exhausted));

  const auto next = resolver.add(strategies, Strategy{});
  EXPECT_EQ(next, (StrategyStoreHandle{1, 0}));
  EXPECT_EQ(resolver.get_if_present(strategies, exhausted), nullptr);
  EXPECT_EQ(resolver.get_if_present(strategies, StrategyStoreHandle{0, 0}),
            nullptr);
}
