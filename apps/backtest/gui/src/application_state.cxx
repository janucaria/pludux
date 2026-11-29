module;

#include <map>

#include <algorithm>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <queue>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

export module pludux.apps.backtest.application_state;

import pludux.backtest;
import pludux.apps.backtest.portfolio_strategy_selections;

import pludux.apps.backtest.document_state;
import pludux.apps.backtest.view_state;

export namespace pludux::apps {

class ApplicationState {
public:
  ApplicationState() = default;

  ApplicationState(backtest::Store store,
                   DocumentState document_state,
                   ViewState view_state)
  : store_{std::move(store)}
  , document_state_{std::move(document_state)}
  , view_state_{std::move(view_state)}
  {
    normalize_portfolio_strategy_selections();
  }

  auto store(this const ApplicationState& self) noexcept
   -> const backtest::Store&
  {
    return self.store_;
  }

  auto store(this ApplicationState& self) noexcept -> backtest::Store&
  {
    return self.store_;
  }

  auto document_state(this const ApplicationState& self) noexcept
   -> const DocumentState&
  {
    return self.document_state_;
  }

  auto view_state(this const ApplicationState& self) noexcept
   -> const ViewState&
  {
    return self.view_state_;
  }

  void view_state(ViewState value)
  {
    view_state_ = std::move(value);
  }

  auto imgui_ini_settings(this const ApplicationState& self) noexcept
   -> const std::string&
  {
    return self.view_state_.imgui_ini_settings();
  }

  void imgui_ini_settings(this ApplicationState& self,
                          std::string settings) noexcept
  {
    self.view_state_.imgui_ini_settings(std::move(settings));
  }

  void select_system(this ApplicationState& self,
                     backtest::SystemStoreHandle system_handle)
  {
    self.view_state_.selected_system_handle(system_handle);
  }

  void select_strategy(this ApplicationState& self,
                       backtest::StrategyStoreHandle strategy_handle)
  {
    self.view_state_.selected_strategy_handle(strategy_handle);
  }

  void select_portfolio(this ApplicationState& self,
                        backtest::PortfolioStoreHandle handle)
  {
    self.view_state_.selected_portfolio_handle(handle);
    self.normalize_portfolio_strategy_selection(handle);
  }

  void deselect_portfolio_strategy(this ApplicationState& self,
                                   backtest::PortfolioStoreHandle handle)
  {
    self.view_state_.portfolio_strategy_selections().deactivate(handle);
  }

  void select_portfolio_context(this ApplicationState& self,
                                backtest::PortfolioStoreHandle handle,
                                bool expanded)
  {
    self.select_portfolio(handle);
    if(!expanded) {
      self.deselect_portfolio_strategy(handle);
      return;
    }
    const auto remembered =
     self.view_state_.portfolio_strategy_selections().remembered(handle);
    if(remembered && self.select_portfolio_strategy(handle, *remembered)) {
      return;
    }
    const auto* portfolio = self.get_portfolio_if_present(handle);
    if(!portfolio) {
      return;
    }
    for(const auto strategy : self.expanded_system_strategies(*portfolio)) {
      if(self.select_portfolio_strategy(handle, strategy)) {
        return;
      }
    }
  }

  auto
  select_portfolio_strategy(this ApplicationState& self,
                            backtest::PortfolioStoreHandle portfolio_handle,
                            PortfolioStrategyKey strategy) -> bool
  {
    const auto* portfolio =
     self.store_.get_portfolio_if_present(portfolio_handle);
    if(!portfolio) {
      return false;
    }
    const auto strategies = self.expanded_system_strategies(*portfolio);
    if(std::ranges::find(strategies, strategy) == strategies.end()) {
      return false;
    }
    const auto* backtest =
     self.store_.get_system_if_present(strategy.run.system_handle);
    if(!backtest || strategy.strategy_index >= backtest->strategy_count() ||
        !self.store_.get_asset_if_present(strategy.run.asset_handle)) {
      return false;
    }
    if(!self.strategy_if_present(*backtest, strategy.strategy_index) ||
       !self.get_profile_if_present(backtest->profile_handle())) {
      return false;
    }

    self.view_state_.selected_portfolio_handle(portfolio_handle);
    self.view_state_.portfolio_strategy_selections().remember(
      portfolio_handle, strategy);
    return true;
  }

  auto
   selected_portfolio_strategy(this const ApplicationState& self) noexcept
    -> std::optional<PortfolioStrategyKey>
  {
    return self.view_state_.portfolio_strategy_selections().lookup(
     self.view_state_.selected_portfolio_handle());
  }

  auto expanded_system_strategies(this const ApplicationState& self,
                                const backtest::Portfolio& portfolio)
    -> std::vector<PortfolioStrategyKey>
  {
    auto strategies = std::vector<PortfolioStrategyKey>{};
      for(const auto system_handle : portfolio.system_handles()) {
      const auto* configured_backtest =
         self.store_.get_system_if_present(system_handle);
      if(!configured_backtest) {
         strategies.push_back({{system_handle, {}}, 0});
        continue;
      }

      const auto append_asset_strategies = [&](const auto asset_handle) {
        const auto strategy_count = configured_backtest->strategy_count();
        if(!std::in_range<std::uint32_t>(strategy_count)) {
          throw std::length_error{"Too many strategies in a System"};
        }
        for(auto strategy_index = std::uint32_t{};
            strategy_index < strategy_count;
            ++strategy_index) {
          strategies.push_back({{system_handle, asset_handle}, strategy_index});
        }
      };
      const auto* watchlist = self.store_.get_watchlist_if_present(
       configured_backtest->watchlist_handle());
      if(!watchlist) {
         append_asset_strategies(backtest::AssetStoreHandle{});
        continue;
      }
      for(const auto asset_handle : watchlist->all_asset_handles()) {
         append_asset_strategies(asset_handle);
      }
    }
    return strategies;
  }

  auto expanded_strategy_runs(this const ApplicationState& self,
                              const backtest::Portfolio& portfolio)
   -> std::vector<backtest::BacktestRunKey>
  {
    auto runs = std::vector<backtest::BacktestRunKey>{};
      for(const auto system_handle : portfolio.system_handles()) {
      const auto* configured_backtest =
         self.store_.get_system_if_present(system_handle);
      if(!configured_backtest) {
        continue;
      }
      const auto* watchlist = self.store_.get_watchlist_if_present(
       configured_backtest->watchlist_handle());
      if(!watchlist) {
        continue;
      }
      for(const auto asset_handle : watchlist->all_asset_handles()) {
        if(self.store_.get_asset_if_present(asset_handle)) {
            runs.push_back({system_handle, asset_handle});
        }
      }
    }
    return runs;
  }

  auto selected_portfolio_handle(this const ApplicationState& self) noexcept
   -> backtest::PortfolioStoreHandle
  {
    return self.view_state_.selected_portfolio_handle();
  }

  auto selected_portfolio_if_present(this ApplicationState& self) noexcept
   -> backtest::Portfolio*
  {
    return self.store_.get_portfolio_if_present(
     self.view_state_.selected_portfolio_handle());
  }

  auto selected_portfolio_if_present(this const ApplicationState& self) noexcept
   -> const backtest::Portfolio*
  {
    return self.store_.get_portfolio_if_present(
     self.view_state_.selected_portfolio_handle());
  }

  auto get_portfolio_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::PortfolioStoreHandle>&
  {
    return self.document_state_.portfolio_handles();
  }

  auto get_portfolio_handles(this ApplicationState& self) noexcept
   -> std::vector<backtest::PortfolioStoreHandle>&
  {
    return self.document_state_.portfolio_handles();
  }

  void reorder_list_portfolio(this ApplicationState& self,
                              std::size_t from_index,
                              std::size_t to_index) noexcept
  {
    self.document_state_.reorder_portfolio_handle(from_index, to_index);
  }

  auto add_portfolio(this ApplicationState& self, backtest::Portfolio portfolio)
   -> std::optional<backtest::PortfolioStoreHandle>
  {
    const auto handle = self.store_.add_portfolio(std::move(portfolio));
    if(handle) {
      self.document_state_.add_portfolio_handle(*handle);
      self.store_.add_portfolio_results(*handle, {});
    }
    return handle;
  }

  auto get_portfolio(this const ApplicationState& self,
                     backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::Portfolio&
  {
    return self.store_.get_portfolio(handle);
  }

  auto get_portfolio(this ApplicationState& self,
                     backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::Portfolio&
  {
    return self.store_.get_portfolio(handle);
  }

  auto get_portfolio_if_present(this const ApplicationState& self,
                                backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::Portfolio*
  {
    return self.store_.get_portfolio_if_present(handle);
  }

  auto get_portfolio_if_present(this ApplicationState& self,
                                backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::Portfolio*
  {
    return self.store_.get_portfolio_if_present(handle);
  }

  auto update_portfolio(this ApplicationState& self,
                        backtest::PortfolioStoreHandle handle,
                        backtest::Portfolio portfolio) -> bool
  {
    if(!self.store_.update_portfolio(handle, std::move(portfolio))) {
      return false;
    }
    self.normalize_portfolio_strategy_selection(handle);
    self.reset_portfolio(handle);
    return true;
  }

  auto rerun_portfolio(this ApplicationState& self,
                       backtest::PortfolioStoreHandle handle) -> bool
  {
    if(!self.store_.get_portfolio_if_present(handle)) {
      return false;
    }
    self.reset_portfolio(handle);
    return true;
  }

  auto remove_portfolio(this ApplicationState& self,
                        backtest::PortfolioStoreHandle handle) -> bool
  {
    if(!self.store_.remove_portfolio(handle)) {
      return false;
    }
    self.document_state_.remove_portfolio_handle(handle);
     self.view_state_.portfolio_strategy_selections().remove_portfolio(
     handle);
    if(self.view_state_.selected_portfolio_handle() == handle) {
      self.view_state_.selected_portfolio_handle({});
    }
    self.store_.remove_portfolio_results(handle);
    return true;
  }

  auto selected_system_handle(this const ApplicationState& self) noexcept
     -> backtest::SystemStoreHandle
  {
    return self.view_state_.selected_system_handle();
  }

  auto selected_system(this const ApplicationState& self) noexcept
     -> const backtest::System&
  {
    const auto selected_system_handle = self.view_state_.selected_system_handle();
    return self.store_.get_system(selected_system_handle);
  }

  auto selected_system(this ApplicationState& self) noexcept
     -> backtest::System&
  {
    const auto selected_system_handle = self.view_state_.selected_system_handle();
    return self.store_.get_system(selected_system_handle);
  }

  auto selected_system_if_present(this ApplicationState& self) noexcept
     -> backtest::System*
  {
    const auto selected_system_handle = self.view_state_.selected_system_handle();
    return self.store_.get_system_if_present(selected_system_handle);
  }

  auto selected_system_if_present(this const ApplicationState& self) noexcept
     -> const backtest::System*
  {
    const auto selected_system_handle = self.view_state_.selected_system_handle();
    return self.store_.get_system_if_present(selected_system_handle);
  }

  auto get_system_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::SystemStoreHandle>&
  {
    return self.document_state_.system_handles();
  }

  auto get_system_handles(this ApplicationState& self) noexcept
   -> std::vector<backtest::SystemStoreHandle>&
  {
    return self.document_state_.system_handles();
  }

  void reorder_list_system(this ApplicationState& self,
                             std::size_t from_index,
                             std::size_t to_index)
  {
    self.document_state_.reorder_system_handle(from_index, to_index);
  }

  auto add_system(this ApplicationState& self, backtest::System system)
    -> std::optional<backtest::SystemStoreHandle>
  {
    const auto handle_opt = self.store_.add_system(std::move(system));
    if(handle_opt) {
      self.document_state_.add_system_handle(*handle_opt);
    }
    return handle_opt;
  }

  auto get_system(this const ApplicationState& self,
                      backtest::SystemStoreHandle handle) noexcept
    -> const backtest::System&
  {
    return self.store_.get_system(handle);
  }

  auto get_system(this ApplicationState& self,
                      backtest::SystemStoreHandle handle) noexcept
    -> backtest::System&
  {
    return self.store_.get_system(handle);
  }

  auto get_system_if_present(this const ApplicationState& self,
                                 backtest::SystemStoreHandle handle) noexcept
    -> const backtest::System*
  {
    return self.store_.get_system_if_present(handle);
  }

  auto get_system_if_present(this ApplicationState& self,
                                 backtest::SystemStoreHandle handle) noexcept
    -> backtest::System*
  {
    return self.store_.get_system_if_present(handle);
  }

  auto update_system(this ApplicationState& self,
                         backtest::SystemStoreHandle handle,
                         backtest::System system) -> bool
  {
    if(self.store_.update_system(handle, std::move(system))) {
      self.reset_system(handle);
      self.normalize_portfolio_strategy_selections();
      return true;
    }

    return false;
  }

  auto remove_system(this ApplicationState& self,
                          backtest::SystemStoreHandle handle) -> bool
  {
    if(self.store_.remove_system(handle)) {
      self.document_state_.remove_system_handle(handle);
      self.view_state_.portfolio_strategy_selections().remove_system(
       handle);

      if(self.view_state_.selected_system_handle() == handle) {
        self.view_state_.selected_system_handle({});
      }

      // Portfolios deliberately retain the missing handle for repair, but
      // their results were produced with the removed System.
      self.reset_system(handle);
      self.normalize_portfolio_strategy_selections();

      return true;
    }
    return false;
  }

  auto get_asset_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::AssetStoreHandle>&
  {
    return self.document_state_.asset_handles();
  }

  void reorder_list_asset(this ApplicationState& self,
                          std::size_t from_index,
                          std::size_t to_index)
  {
    self.document_state_.reorder_asset_handle(from_index, to_index);
  }

  void add_asset(this ApplicationState& self, backtest::Asset asset)
  {
    const auto handle_opt = self.store_.add_asset(std::move(asset));
    if(handle_opt) {
      self.document_state_.add_asset_handle(*handle_opt);
    }
  }

  void import_asset(this ApplicationState& self, backtest::Asset asset)
  {
    for(const auto handle : self.get_asset_handles()) {
      const auto& existing = self.get_asset(handle);
      if(existing.name() == asset.name()) {
        auto fields = existing.field_resolver();
        fields.datetime_field(asset.field_resolver().datetime_field());
        asset.field_resolver(std::move(fields));
        self.update_asset(handle, std::move(asset));
        return;
      }
    }
    self.add_asset(std::move(asset));
  }

  auto get_asset(this const ApplicationState& self,
                 backtest::AssetStoreHandle handle) noexcept
   -> const backtest::Asset&
  {
    return self.store_.get_asset(handle);
  }

  auto get_asset_if_present(this const ApplicationState& self,
                            backtest::AssetStoreHandle handle) noexcept
   -> const backtest::Asset*
  {
    return self.store_.get_asset_if_present(handle);
  }

  auto update_asset(this ApplicationState& self,
                    backtest::AssetStoreHandle handle,
                    backtest::Asset edit_asset) -> bool
  {
    const auto& asset = self.get_asset_if_present(handle);
    if(!asset) {
      return false;
    }

    const auto reset_backtests =
     asset->name() != edit_asset.name() || !asset->equivalent_rules(edit_asset);

    if(self.store_.update_asset(handle, std::move(edit_asset))) {
      if(reset_backtests) {
        self.external_asset_timestamps_.erase(handle.slot_index());
        self.reset_systems_referencing_asset(handle);
        for(const auto watchlist_handle :
            self.document_state_.watchlist_handles()) {
          const auto* watchlist =
           self.store_.get_watchlist_if_present(watchlist_handle);
          if(watchlist &&
             std::ranges::find(watchlist->all_asset_handles(), handle) !=
              watchlist->all_asset_handles().end()) {
            self.reset_watchlist(watchlist_handle);
          }
        }
      }

      return true;
    }

    return false;
  }

  auto remove_asset(this ApplicationState& self,
                    backtest::AssetStoreHandle handle) -> bool
  {
    if(self.store_.remove_asset(handle)) {
      self.document_state_.remove_asset_handle(handle);
      self.external_asset_timestamps_.erase(handle.slot_index());
      self.reset_systems_referencing_asset(handle);

      for(const auto watchlist_handle :
          self.document_state_.watchlist_handles()) {
        const auto* watchlist =
         self.store_.get_watchlist_if_present(watchlist_handle);
        if(watchlist &&
           std::ranges::find(watchlist->all_asset_handles(), handle) !=
            watchlist->all_asset_handles().end()) {
          self.reset_watchlist(watchlist_handle);
        }
      }
      self.view_state_.portfolio_strategy_selections().remove_asset(
       handle);
      self.normalize_portfolio_strategy_selections();

      return true;
    }

    return false;
  }

  auto get_watchlist_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::WatchlistStoreHandle>&
  {
    return self.document_state_.watchlist_handles();
  }

  void reorder_list_watchlist(this ApplicationState& self,
                              std::size_t from_index,
                              std::size_t to_index)
  {
    self.document_state_.reorder_watchlist_handle(from_index, to_index);
  }

  auto add_watchlist(this ApplicationState& self, backtest::Watchlist watchlist)
   -> std::optional<backtest::WatchlistStoreHandle>
  {
    const auto handle = self.store_.add_watchlist(std::move(watchlist));
    if(handle) {
      self.document_state_.add_watchlist_handle(*handle);
    }
    return handle;
  }

  auto get_watchlist(this const ApplicationState& self,
                     backtest::WatchlistStoreHandle handle) noexcept
   -> const backtest::Watchlist&
  {
    return self.store_.get_watchlist(handle);
  }

  auto get_watchlist_if_present(this const ApplicationState& self,
                                backtest::WatchlistStoreHandle handle) noexcept
   -> const backtest::Watchlist*
  {
    return self.store_.get_watchlist_if_present(handle);
  }

  auto update_watchlist(this ApplicationState& self,
                        backtest::WatchlistStoreHandle handle,
                        backtest::Watchlist watchlist) -> bool
  {
    const auto* existing = self.store_.get_watchlist_if_present(handle);
    if(!existing) {
      return false;
    }
    const auto rules_changed = !existing->equivalent_rules(watchlist);
    if(!self.store_.update_watchlist(handle, std::move(watchlist))) {
      return false;
    }
    if(rules_changed) {
      self.reset_watchlist(handle);
      self.normalize_portfolio_strategy_selections();
    }
    return true;
  }

  auto remove_watchlist(this ApplicationState& self,
                        backtest::WatchlistStoreHandle handle) -> bool
  {
    if(!self.store_.remove_watchlist(handle)) {
      return false;
    }
    self.document_state_.remove_watchlist_handle(handle);
    self.reset_watchlist(handle);
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto get_strategy_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::StrategyStoreHandle>&
  {
    return self.document_state_.strategy_handles();
  }

  void reorder_list_strategy(this ApplicationState& self,
                             std::size_t from_index,
                             std::size_t to_index)
  {
    self.document_state_.reorder_strategy_handle(from_index, to_index);
  }

  void add_strategy(this ApplicationState& self, backtest::Strategy strategy)
  {
    const auto handle_opt = self.store_.add_strategy(std::move(strategy));
    if(handle_opt) {
      self.document_state_.add_strategy_handle(*handle_opt);
    }
  }

  auto get_strategy(this const ApplicationState& self,
                     backtest::StrategyStoreHandle handle) noexcept
   -> const backtest::Strategy&
  {
    return self.store_.get_strategy(handle);
  }

  auto get_strategy_if_present(this const ApplicationState& self,
                                backtest::StrategyStoreHandle handle) noexcept
   -> const backtest::Strategy*
  {
    return self.store_.get_strategy_if_present(handle);
  }

  auto update_strategy(this ApplicationState& self,
                         backtest::StrategyStoreHandle handle,
                         backtest::Strategy edit_strategy) -> bool
  {
    const auto& strategy = self.get_strategy_if_present(handle);
    if(!strategy) {
      return false;
    }

    const auto rules_changed = !strategy->equivalent_rules(edit_strategy);

    if(self.store_.update_strategy(handle, std::move(edit_strategy))) {
      // This happens while an EditCommand is still working on its candidate
      // state, so both the Strategy and dependent stored input values participate
      // in the same StateDiff used by undo and redo.
      self.strategy_call_requirements_.erase(handle.slot_index());
      self.strategy_external_fields_.erase(handle.slot_index());
      self.sync_setup_inputs(handle);
      if(rules_changed) {
        self.reset_systems_referencing_strategy(handle);
      }

      return true;
    }

    return false;
  }

  auto remove_strategy(this ApplicationState& self,
                        backtest::StrategyStoreHandle handle) -> bool
  {
    if(self.store_.remove_strategy(handle)) {
      self.document_state_.remove_strategy_handle(handle);
      self.strategy_call_requirements_.erase(handle.slot_index());
      self.strategy_external_fields_.erase(handle.slot_index());

      self.reset_systems_referencing_strategy(handle);
      self.normalize_portfolio_strategy_selections();

      return true;
    }

    return false;
  }

  auto get_market_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::MarketStoreHandle>&
  {
    return self.document_state_.market_handles();
  }

  void reorder_list_market(this ApplicationState& self,
                           std::size_t from_index,
                           std::size_t to_index)
  {
    self.document_state_.reorder_market_handle(from_index, to_index);
  }

  void add_market(this ApplicationState& self, backtest::Market market)
  {
    const auto handle_opt = self.store_.add_market(std::move(market));
    if(handle_opt) {
      self.document_state_.add_market_handle(*handle_opt);
    }
  }

  auto get_market(this const ApplicationState& self,
                  backtest::MarketStoreHandle handle) noexcept
   -> const backtest::Market&
  {
    return self.store_.get_market(handle);
  }

  auto get_market_if_present(this const ApplicationState& self,
                             backtest::MarketStoreHandle handle) noexcept
   -> const backtest::Market*
  {
    return self.store_.get_market_if_present(handle);
  }

  auto update_market(this ApplicationState& self,
                     backtest::MarketStoreHandle handle,
                     backtest::Market edit_market) -> bool
  {
    const auto& market = self.get_market_if_present(handle);
    if(!market) {
      return false;
    }

    const auto reset_portfolios = !market->equivalent_rules(edit_market);

    if(self.store_.update_market(handle, std::move(edit_market))) {
      if(reset_portfolios) {
        for(const auto portfolio_handle :
            self.document_state_.portfolio_handles()) {
          const auto* portfolio =
           self.store_.get_portfolio_if_present(portfolio_handle);
          if(portfolio && portfolio->market_handle() == handle) {
            self.reset_portfolio(portfolio_handle);
          }
        }
      }

      return true;
    }

    return false;
  }

  auto remove_market(this ApplicationState& self,
                     backtest::MarketStoreHandle handle) -> bool
  {
    if(self.store_.remove_market(handle)) {
      self.document_state_.remove_market_handle(handle);

      for(const auto portfolio_handle :
          self.document_state_.portfolio_handles()) {
        const auto* portfolio =
         self.store_.get_portfolio_if_present(portfolio_handle);
        if(portfolio && portfolio->market_handle() == handle) {
          self.reset_portfolio(portfolio_handle);
        }
      }

      return true;
    }

    return false;
  }

  auto get_broker_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::BrokerStoreHandle>&
  {
    return self.document_state_.broker_handles();
  }

  void reorder_list_broker(this ApplicationState& self,
                           std::size_t from_index,
                           std::size_t to_index)
  {
    self.document_state_.reorder_broker_handle(from_index, to_index);
  }

  void add_broker(this ApplicationState& self, backtest::Broker broker)
  {
    const auto handle_opt = self.store_.add_broker(std::move(broker));
    if(handle_opt) {
      self.document_state_.add_broker_handle(*handle_opt);
    }
  }

  auto get_broker(this const ApplicationState& self,
                  backtest::BrokerStoreHandle handle) noexcept
   -> const backtest::Broker&
  {
    return self.store_.get_broker(handle);
  }

  auto get_broker_if_present(this const ApplicationState& self,
                             backtest::BrokerStoreHandle handle) noexcept
   -> const backtest::Broker*
  {
    return self.store_.get_broker_if_present(handle);
  }

  auto update_broker(this ApplicationState& self,
                     backtest::BrokerStoreHandle handle,
                     backtest::Broker edit_broker) -> bool
  {
    const auto& broker = self.get_broker_if_present(handle);
    if(!broker) {
      return false;
    }

    const auto reset_portfolios = !broker->equivalent_rules(edit_broker);

    if(self.store_.update_broker(handle, std::move(edit_broker))) {
      if(reset_portfolios) {
        for(const auto portfolio_handle :
            self.document_state_.portfolio_handles()) {
          const auto* portfolio =
           self.store_.get_portfolio_if_present(portfolio_handle);
          if(portfolio && portfolio->broker_handle() == handle) {
            self.reset_portfolio(portfolio_handle);
          }
        }
      }

      return true;
    }

    return false;
  }

  auto remove_broker(this ApplicationState& self,
                     backtest::BrokerStoreHandle handle) -> bool
  {
    if(self.store_.remove_broker(handle)) {
      self.document_state_.remove_broker_handle(handle);

      for(const auto portfolio_handle :
          self.document_state_.portfolio_handles()) {
        const auto* portfolio =
         self.store_.get_portfolio_if_present(portfolio_handle);
        if(portfolio && portfolio->broker_handle() == handle) {
          self.reset_portfolio(portfolio_handle);
        }
      }

      return true;
    }

    return false;
  }

  auto get_profile_handles(this const ApplicationState& self) noexcept
   -> const std::vector<backtest::ProfileStoreHandle>&
  {
    return self.document_state_.profile_handles();
  }

  void reorder_list_profile(this ApplicationState& self,
                            std::size_t from_index,
                            std::size_t to_index)
  {
    self.document_state_.reorder_profile_handle(from_index, to_index);
  }

  void add_profile(this ApplicationState& self, backtest::Profile profile)
  {
    const auto handle_opt = self.store_.add_profile(std::move(profile));
    if(handle_opt) {
      self.document_state_.add_profile_handle(*handle_opt);
    }
  }

  auto get_profile(this const ApplicationState& self,
                   backtest::ProfileStoreHandle handle) noexcept
   -> const backtest::Profile&
  {
    return self.store_.get_profile(handle);
  }

  auto get_profile_if_present(this const ApplicationState& self,
                              backtest::ProfileStoreHandle handle) noexcept
   -> const backtest::Profile*
  {
    return self.store_.get_profile_if_present(handle);
  }

  auto update_profile(this ApplicationState& self,
                      backtest::ProfileStoreHandle handle,
                      backtest::Profile edit_profile) -> bool
  {
    const auto& profile = self.get_profile_if_present(handle);
    if(!profile) {
      return false;
    }

    const auto reset_backtests = !profile->equivalent_rules(edit_profile);
    if(self.store_.update_profile(handle, std::move(edit_profile))) {
      if(reset_backtests) {
        self.reset_systems_referencing_profile(handle);
      }

      return true;
    }

    return false;
  }

  auto remove_profile(this ApplicationState& self,
                      backtest::ProfileStoreHandle handle) -> bool
  {
    if(self.store_.remove_profile(handle)) {
      self.document_state_.remove_profile_handle(handle);

      self.reset_systems_referencing_profile(handle);
      self.normalize_portfolio_strategy_selections();

      return true;
    }

    return false;
  }

  auto selected_strategy_handle(this const ApplicationState& self) noexcept
   -> backtest::StrategyStoreHandle
  {
    return self.view_state_.selected_strategy_handle();
  }

  auto selected_strategy_if_present(this ApplicationState& self) noexcept
   -> backtest::Strategy*
  {
    return self.store_.get_strategy_if_present(
     self.view_state_.selected_strategy_handle());
  }

  auto selected_strategy_if_present(this const ApplicationState& self) noexcept
   -> const backtest::Strategy*
  {
    return self.store_.get_strategy_if_present(
     self.view_state_.selected_strategy_handle());
  }


  auto get_portfolio_results(this const ApplicationState& self,
                             backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::PortfolioResults&
  {
    return self.store_.get_portfolio_results(handle);
  }

  auto get_portfolio_results(this ApplicationState& self,
                             backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::PortfolioResults&
  {
    return self.store_.get_portfolio_results(handle);
  }

  auto get_portfolio_results_if_present(
   this const ApplicationState& self,
   backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::PortfolioResults*
  {
    return self.store_.get_portfolio_results_if_present(handle);
  }

  auto get_portfolio_results_if_present(
   this ApplicationState& self, backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::PortfolioResults*
  {
    return self.store_.get_portfolio_results_if_present(handle);
  }

  auto update_portfolio_results(this ApplicationState& self,
                                backtest::PortfolioStoreHandle handle,
                                backtest::PortfolioResults results) -> bool
  {
    return self.store_.update_portfolio_results(handle, std::move(results));
  }

  void reset_all_portfolios(this ApplicationState& self)
  {
    for(const auto handle : self.document_state_.portfolio_handles()) {
      self.reset_portfolio(handle);
    }
  }

  void sync_setup_inputs(
   this ApplicationState& self,
   std::optional<backtest::StrategyStoreHandle> changed = std::nullopt)
  {
    for(const auto system_handle : self.get_system_handles()) {
      auto* system = self.get_system_if_present(system_handle);
      if(!system)
        continue;
      for(std::size_t index = 0; index < system->strategy_count(); ++index) {
        auto& setup = system->strategy_setup(index);
        if(changed && *changed != setup.strategy_handle())
          continue;
        if(const auto* strategy =
            self.get_strategy_if_present(setup.strategy_handle()))
          backtest::sync_strategy_inputs(setup, *strategy);
      }
    }
  }

  auto get_call_handles() const noexcept
   -> const std::vector<backtest::CallStoreHandle>&
  {
    return document_state_.call_handles();
  }

  auto get_call_if_present(backtest::CallStoreHandle handle) const noexcept
   -> const backtest::Call*
  {
    return store_.get_call_if_present(handle);
  }

  auto add_call(backtest::Call call) -> std::optional<backtest::CallStoreHandle>
  {
    const auto handle = store_.add_call(std::move(call));
    if(handle)
      document_state_.add_call_handle(*handle);
    return handle;
  }

  bool update_call(backtest::CallStoreHandle handle, backtest::Call call)
  {
    const auto* previous = get_call_if_present(handle);
    if(!previous || *previous == call)
      return false;
    const auto records_changed = !previous->same_records(call);
    if(!store_.update_call(handle, std::move(call)))
      return false;
    if(records_changed) {
      std::erase_if(call_bindings_, [&](const auto& binding) {
        return binding.key.call == handle;
      });
      for(const auto portfolio : get_portfolio_handles()) {
        if(portfolio_selects_call(portfolio, handle))
          reset_portfolio(portfolio);
      }
    }
    return true;
  }

  bool call_in_use(backtest::CallStoreHandle handle) const noexcept
  {
    return std::ranges::any_of(get_system_handles(), [&](const auto system) {
      const auto* configured = get_system_if_present(system);
      return configured && configured->call_handle() == handle;
    });
  }

  bool remove_call(backtest::CallStoreHandle handle)
  {
    if(call_in_use(handle) || !store_.remove_call(handle))
      return false;
    document_state_.remove_call_handle(handle);
    std::erase_if(call_bindings_, [&](const auto& binding) {
      return binding.key.call == handle;
    });
    return true;
  }

  // Apply only the Calls arena and its metadata while runners for other
  // Portfolios keep their references to the rest of the store.
  auto apply_call_resources(
   std::vector<backtest::CallStoreHandle> handles,
   backtest::StoreDataResolver<backtest::Call, backtest::CallStoreHandle>
    resolver,
   std::vector<backtest::Call> resources)
   -> std::vector<backtest::PortfolioStoreHandle>
  {
    const auto records_changed = [&](const auto handle) {
      const auto* previous = get_call_if_present(handle);
      const auto* current = resolver.get_if_present(resources, handle);
      return previous != current &&
             (!previous || !current || !previous->same_records(*current));
    };
    auto changed = std::vector<backtest::CallStoreHandle>{};
    for(const auto handle : get_call_handles()) {
      if(records_changed(handle))
        changed.push_back(handle);
    }
    for(const auto handle : handles) {
      if(!get_call_if_present(handle) && records_changed(handle))
        changed.push_back(handle);
    }
    auto affected = std::vector<backtest::PortfolioStoreHandle>{};
    if(!changed.empty()) {
      for(const auto portfolio : get_portfolio_handles()) {
        if(std::ranges::any_of(changed, [&](const auto handle) {
             return portfolio_selects_call(portfolio, handle);
           })) {
          affected.push_back(portfolio);
        }
      }
    }
    document_state_.call_handles() = std::move(handles);
    store_.descriptor().call_resolver() = std::move(resolver);
    store_.arena().calls() = std::move(resources);
    std::erase_if(call_bindings_, [&](const auto& binding) {
      return !get_call_if_present(binding.key.call) ||
             std::ranges::find(changed, binding.key.call) != changed.end();
    });
    for(const auto portfolio : affected)
      reset_portfolio(portfolio);
    return affected;
  }

  auto call_requirements(this const ApplicationState& self,
                         backtest::StrategyStoreHandle handle)
   -> const backtest::StrategyCallRequirements&
  {
    const auto found =
     self.strategy_call_requirements_.find(handle.slot_index());
    if(found != self.strategy_call_requirements_.end())
      return found->second;
    return self.strategy_call_requirements_
     .emplace(
      handle.slot_index(),
      backtest::collect_strategy_call_requirements(self.get_strategy(handle)))
     .first->second;
  }

  auto call_fields(this const ApplicationState& self,
                   backtest::StrategyStoreHandle handle)
   -> const std::vector<backtest::CallFieldRequirement>&
  {
    return self.call_requirements(handle).fields;
  }

  auto compiled_calls(this const ApplicationState& self,
                      const backtest::System& system)
   -> std::shared_ptr<const backtest::CompiledCalls>
  {
    if(!system.call_handle().valid())
      return {};
    const auto* call = self.get_call_if_present(system.call_handle());
    if(!call)
      throw std::invalid_argument{"The selected Call is unavailable"};
    auto key = CallBindingKey{.call = system.call_handle()};
    for(std::size_t i = 0; i < system.strategy_count(); ++i) {
      auto& mapped = key.setups.emplace_back();
      if(self.strategy_if_present(system, i)) {
        const auto& requirements =
         self.call_requirements(system.strategy_handle(i));
        const auto& mappings = system.strategy_setup(i).call_mappings();
        for(const auto& [tag, field] : requirements.fields) {
          const auto group = mappings.find(tag);
          if(field.empty() || group == mappings.end() ||
             !group->second.contains(field) ||
             group->second.at(field).empty()) {
            throw std::invalid_argument{
             std::format("Map the Call field '{}' for tag '{}'", field, tag)};
          }
          mapped[tag].emplace(field, group->second.at(field));
        }
      }
    }
    const auto* watchlist =
     self.get_watchlist_if_present(system.watchlist_handle());
    if(!watchlist)
      throw std::invalid_argument{"Select a Watchlist for the Call"};
    for(const auto handle : watchlist->all_asset_handles()) {
      const auto* asset = self.get_asset_if_present(handle);
      if(!asset)
        throw std::invalid_argument{"The Watchlist contains a missing Asset"};
      key.names.push_back(asset->name());
    }
    // Readiness and multiple windows query the same binding on each frame.
    const auto found =
     std::ranges::find(self.call_bindings_, key, &CallBinding::key);
    if(found != self.call_bindings_.end()) {
      if(!found->error.empty())
        throw std::invalid_argument{found->error};
      return found->compiled;
    }
    if(self.call_bindings_.size() >= 2 + self.get_system_handles().size())
      self.call_bindings_.erase(self.call_bindings_.begin());
    auto& entry = self.call_bindings_.emplace_back(CallBinding{std::move(key)});
    try {
      entry.compiled =
       std::make_shared<const backtest::CompiledCalls>(backtest::compile_calls(
        call->records(), entry.key.names, entry.key.setups));
    } catch(const std::invalid_argument& error) {
      entry.error = error.what();
      throw;
    }
    return entry.compiled;
  }

  auto external_fields(this const ApplicationState& self,
                       const backtest::System& system)
   -> std::vector<backtest::ExternFieldNode>
  {
    auto fields = std::vector<backtest::ExternFieldNode>{};
    for(std::size_t i = 0; i < system.strategy_count(); ++i) {
      const auto handle = system.strategy_handle(i);
      const auto* strategy = self.get_strategy_if_present(handle);
      if(!strategy)
        continue;
      auto found = self.strategy_external_fields_.find(handle.slot_index());
      if(found == self.strategy_external_fields_.end()) {
        found = self.strategy_external_fields_
                 .emplace(handle.slot_index(),
                          backtest::collect_strategy_external_fields(*strategy))
                 .first;
      }
      fields.insert(fields.end(), found->second.begin(), found->second.end());
    }
    return fields;
  }

  auto external_configuration_error(this const ApplicationState& self,
                                    const backtest::System& system)
   -> std::string
  {
    for(const auto& node : self.external_fields(system)) {
      const auto error = [&](const std::string& reason) {
        return std::format(
         "System '{}', external reference '{}', field '{}': {}",
         system.name(),
         node.reference(),
         node.field(),
         reason);
      };
      if(node.reference().empty() || node.field().empty())
        return error("name the reference and field in the Strategy editor");
      const auto& bindings = system.external_bindings();
      const auto binding = bindings.find(node.reference());
      if(binding == bindings.end())
        return error("select an Asset for this reference");
      const auto* asset = self.get_asset_if_present(binding->second);
      if(!asset)
        return error("the bound Asset is missing. Select an imported Asset.");
      const auto& field =
       backtest::ExternalAssetData::mapped_field(*asset, node.field());
      if(!asset->history().contains(field))
        return error(
         std::format("Asset '{}' does not provide this field", asset->name()));
      const auto asset_slot = binding->second.slot_index();
      auto valid = self.external_asset_timestamps_.find(asset_slot);
      if(valid == self.external_asset_timestamps_.end()) {
        valid = self.external_asset_timestamps_
                 .emplace(asset_slot,
                          backtest::ExternalAssetData::valid_timestamps(*asset))
                 .first;
      }
      if(!valid->second)
        return error(std::format(
         "Asset '{}' needs finite, strictly increasing candle timestamps",
         asset->name()));
    }
    return {};
  }

  auto compile_external_data(this const ApplicationState& self,
                             const backtest::System& system)
   -> std::shared_ptr<const backtest::ExternalAssetData>
  {
    if(auto error = self.external_configuration_error(system); !error.empty())
      throw std::invalid_argument{std::move(error)};
    const auto fields = self.external_fields(system);
    if(fields.empty())
      return {};
    auto data = std::make_shared<backtest::ExternalAssetData>();
    for(const auto& node : fields) {
      const auto& asset =
       self.get_asset(system.external_bindings().at(node.reference()));
      data->add_field(node.reference(), node.field(), asset);
    }
    return data;
  }

  auto is_system_ready(this const ApplicationState& self,
                       const backtest::System& ready_system) noexcept -> bool
  {
    {
      const auto* watchlist =
       self.get_watchlist_if_present(ready_system.watchlist_handle());
      if(!watchlist || watchlist->all_asset_handles().empty()) {
        return false;
      }
      for(const auto asset_handle : watchlist->all_asset_handles()) {
        if(!self.get_asset_if_present(asset_handle)) {
          return false;
        }
      }
    }
    if(!self.get_profile_if_present(ready_system.profile_handle())) return false;
    for(auto index = std::size_t{}; index < ready_system.strategy_count();
        ++index) {
      const auto* strategy = self.strategy_if_present(ready_system, index);
      if(!strategy) {
        return false;
      }
    }

    try {
      if(!self.external_configuration_error(ready_system).empty())
        return false;
      self.compiled_calls(ready_system);
    } catch(const std::invalid_argument&) {
      return false;
    }
    return true;
  }

  auto is_portfolio_ready(this const ApplicationState& self,
                          const backtest::Portfolio& portfolio) noexcept -> bool
  {
    if(!self.get_market_if_present(portfolio.market_handle()) ||
       !self.get_broker_if_present(portfolio.broker_handle()) ||
         portfolio.system_handles().empty()) {
      return false;
    }
    for(const auto handle : portfolio.system_handles()) {
      const auto* system = self.get_system_if_present(handle);
      if(!system || !self.is_system_ready(*system)) {
        return false;
      }
    }
    return true;
  }

private:
  bool portfolio_selects_call(backtest::PortfolioStoreHandle portfolio_handle,
                              backtest::CallStoreHandle call) const noexcept
  {
    const auto* portfolio = get_portfolio_if_present(portfolio_handle);
    return portfolio &&
           std::ranges::any_of(
            portfolio->system_handles(), [&](const auto system_handle) {
              const auto* system = get_system_if_present(system_handle);
              return system && system->call_handle() == call;
            });
  }

  struct CallBindingKey {
    backtest::CallStoreHandle call;
    std::vector<backtest::CallMappings> setups;
    std::vector<std::string> names;
    auto operator==(const CallBindingKey&) const -> bool = default;
  };
  struct CallBinding {
    CallBindingKey key;
    std::shared_ptr<const backtest::CompiledCalls> compiled;
    std::string error;
  };
  mutable std::vector<CallBinding> call_bindings_;

  mutable std::map<backtest::StoreIndex, backtest::StrategyCallRequirements>
   strategy_call_requirements_;
  mutable std::map<backtest::StoreIndex, std::vector<backtest::ExternFieldNode>>
   strategy_external_fields_;
  mutable std::map<backtest::StoreIndex, bool> external_asset_timestamps_;

  backtest::Store store_{};
  DocumentState document_state_{};
  ViewState view_state_{};

  void normalize_portfolio_strategy_selection(
   this ApplicationState& self, backtest::PortfolioStoreHandle portfolio_handle)
  {
    auto& selections = self.view_state_.portfolio_strategy_selections();
    const auto* portfolio =
     self.store_.get_portfolio_if_present(portfolio_handle);
    if(!portfolio) {
      selections.remove_portfolio(portfolio_handle);
      return;
    }

    const auto strategies = self.expanded_system_strategies(*portfolio);
    selections.normalize(portfolio_handle, strategies, [&](const auto strategy) {
      const auto* system =
          self.store_.get_system_if_present(strategy.run.system_handle);
      if(!system || strategy.strategy_index >= system->strategy_count() ||
          !self.store_.get_asset_if_present(strategy.run.asset_handle)) {
        return false;
      }
      return self.strategy_if_present(*system, strategy.strategy_index) &&
             self.get_profile_if_present(system->profile_handle());
    });
  }

  void
   normalize_portfolio_strategy_selections(this ApplicationState& self)
  {
    const auto selected_portfolio =
     self.view_state_.selected_portfolio_handle();
    if(std::ranges::find(self.document_state_.portfolio_handles(),
                         selected_portfolio) ==
        self.document_state_.portfolio_handles().end() ||
       !self.store_.get_portfolio_if_present(selected_portfolio)) {
      self.view_state_.selected_portfolio_handle({});
    }

    const auto selected_system = self.view_state_.selected_system_handle();
    if(std::ranges::find(self.document_state_.system_handles(), selected_system) ==
          self.document_state_.system_handles().end() ||
        !self.store_.get_system_if_present(selected_system)) {
       self.view_state_.selected_system_handle({});
    }

    const auto selected_strategy = self.view_state_.selected_strategy_handle();
    if(std::ranges::find(self.document_state_.strategy_handles(), selected_strategy) ==
         self.document_state_.strategy_handles().end() ||
       !self.store_.get_strategy_if_present(selected_strategy)) {
      self.view_state_.selected_strategy_handle({});
    }

    const auto known_selections =
       self.view_state_.portfolio_strategy_selections().selections();
    for(const auto& selection : known_selections) {
      if(std::ranges::find(self.document_state_.portfolio_handles(),
                           selection.portfolio_handle) ==
          self.document_state_.portfolio_handles().end() ||
         !self.store_.get_portfolio_if_present(selection.portfolio_handle)) {
         self.view_state_.portfolio_strategy_selections().remove_portfolio(
         selection.portfolio_handle);
      }
    }

    for(const auto portfolio_handle :
        self.document_state_.portfolio_handles()) {
       self.normalize_portfolio_strategy_selection(portfolio_handle);
    }
  }

  void reset_system(this ApplicationState& self,
                    backtest::SystemStoreHandle handle)
  {
    for(const auto portfolio_handle :
        self.document_state_.portfolio_handles()) {
      const auto* portfolio =
       self.store_.get_portfolio_if_present(portfolio_handle);
      if(portfolio &&
           std::ranges::find(portfolio->system_handles(), handle) !=
            portfolio->system_handles().end()) {
        self.reset_portfolio(portfolio_handle);
      }
    }
  }

  auto strategy_if_present(this const ApplicationState& self,
                           const backtest::System& system,
                           std::size_t index) noexcept -> const backtest::Strategy*
  {
    return self.store_.get_strategy_if_present(system.strategy_handle(index));
  }

  void reset_systems_referencing_strategy(this ApplicationState& self,
                      backtest::StrategyStoreHandle handle)
  {
    for(const auto system_handle : self.document_state_.system_handles()) {
      const auto* system = self.store_.get_system_if_present(system_handle);
      if(!system) continue;
      for(auto index = std::size_t{}; index < system->strategy_count(); ++index) {
        if(system->strategy_handle(index) == handle) {
          self.reset_system(system_handle);
          break;
        }
      }
    }
  }

  void reset_systems_referencing_profile(this ApplicationState& self,
                                         backtest::ProfileStoreHandle handle)
  {
    for(const auto system_handle : self.document_state_.system_handles()) {
      const auto* system = self.get_system_if_present(system_handle);
      if(system && system->profile_handle() == handle)
        self.reset_system(system_handle);
    }
  }

  void reset_systems_referencing_asset(this ApplicationState& self,
                                       backtest::AssetStoreHandle handle)
  {
    for(const auto system_handle : self.get_system_handles()) {
      const auto* system = self.get_system_if_present(system_handle);
      if(system && std::ranges::any_of(system->external_bindings(),
                                       [handle](const auto& binding) {
                                         return binding.second == handle;
                                       })) {
        self.reset_system(system_handle);
      }
    }
  }

  void reset_watchlist(this ApplicationState& self,
                       backtest::WatchlistStoreHandle handle)
  {
    for(const auto system_handle : self.document_state_.system_handles()) {
      const auto* configured_system =
       self.store_.get_system_if_present(system_handle);
      if(configured_system && configured_system->watchlist_handle() == handle) {
        self.reset_system(system_handle);
      }
    }
  }

  void reset_portfolio(this ApplicationState& self,
                       backtest::PortfolioStoreHandle handle)
  {
    self.store_.update_portfolio_results(handle, {});
  }
};

} // namespace pludux::apps
