module;

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

export module pludux.apps.backtest.application_state;

import pludux.backtest;
import pludux.apps.backtest.portfolio_strategy_selections;

import pludux.apps.backtest.view_state;

export namespace pludux::apps {

struct PortfolioStrategies {
  std::vector<PortfolioStrategyKey> ordered;
  std::size_t first_removed_index{};
};

class ApplicationState : public backtest::Workspace {
public:
  ApplicationState() = default;

  ApplicationState(backtest::Workspace workspace, ViewState view_state)
  : Workspace{std::move(workspace)}
  , view_state_{std::move(view_state)}
  {
    normalize_portfolio_strategy_selections();
  }

  auto workspace(this ApplicationState& self) noexcept -> backtest::Workspace&
  {
    return self;
  }

  auto workspace(this const ApplicationState& self) noexcept
   -> const backtest::Workspace&
  {
    return self;
  }

  auto view_state(this const ApplicationState& self) noexcept
   -> const ViewState&
  {
    return self.view_state_;
  }

  void view_state(this ApplicationState& self, ViewState value)
  {
    self.view_state_ = std::move(value);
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
    const auto strategies = self.expanded_system_strategies(*portfolio);
    for(const auto strategy : strategies.ordered) {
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
     self.store().get_portfolio_if_present(portfolio_handle);
    if(!portfolio) {
      return false;
    }
    const auto strategies = self.expanded_system_strategies(*portfolio).ordered;
    if(std::ranges::find(strategies, strategy) == strategies.end()) {
      return false;
    }
    const auto* backtest =
     self.store().get_system_if_present(strategy.run.system_handle);
    if(!backtest || strategy.strategy_index >= backtest->strategy_count() ||
       !self.store().get_asset_if_present(strategy.run.asset_handle)) {
      return false;
    }
    if(!self.strategy_if_present(*backtest, strategy.strategy_index) ||
       !self.get_profile_if_present(backtest->profile_handle())) {
      return false;
    }

    self.view_state_.selected_portfolio_handle(portfolio_handle);
    self.view_state_.portfolio_strategy_selections().remember(portfolio_handle,
                                                              strategy);
    return true;
  }

  auto selected_portfolio_strategy(this const ApplicationState& self) noexcept
   -> std::optional<PortfolioStrategyKey>
  {
    return self.view_state_.portfolio_strategy_selections().lookup(
     self.view_state_.selected_portfolio_handle());
  }

  auto expanded_system_strategies(this const ApplicationState& self,
                                  const backtest::Portfolio& portfolio)
   -> PortfolioStrategies
  {
    auto strategies = PortfolioStrategies{};
    auto removed = std::vector<PortfolioStrategyKey>{};
    for(const auto system_handle : portfolio.system_handles()) {
      const auto* configured_backtest =
       self.store().get_system_if_present(system_handle);
      if(!configured_backtest) {
        strategies.ordered.push_back({{system_handle, {}}, 0});
        continue;
      }

      const auto append_asset_strategies = [&](auto& entries,
                                               const auto asset_handle) {
        const auto strategy_count = configured_backtest->strategy_count();
        if(!std::in_range<std::uint32_t>(strategy_count)) {
          throw std::length_error{"Too many strategies in a System"};
        }
        for(auto strategy_index = std::uint32_t{};
            strategy_index < strategy_count;
            ++strategy_index) {
          entries.push_back({{system_handle, asset_handle}, strategy_index});
        }
      };
      const auto* watchlist = self.store().get_watchlist_if_present(
       configured_backtest->watchlist_handle());
      if(!watchlist) {
        append_asset_strategies(strategies.ordered, backtest::AssetStoreHandle{});
        continue;
      }
      auto members = watchlist->asset_handles();
      for(const auto& event : watchlist->events()) {
        if(event.action == backtest::WatchlistEventAction::Add) {
          members.push_back(event.asset_handle);
        } else {
          std::erase(members, event.asset_handle);
        }
      }
      for(const auto asset_handle : members) {
        append_asset_strategies(strategies.ordered, asset_handle);
      }
      if(members.size() < watchlist->all_asset_handles().size()) {
        for(const auto asset_handle : watchlist->all_asset_handles()) {
          if(std::ranges::find(members, asset_handle) == members.end()) {
            append_asset_strategies(removed, asset_handle);
          }
        }
      }
    }
    strategies.first_removed_index = strategies.ordered.size();
    strategies.ordered.insert(
     strategies.ordered.end(), removed.begin(), removed.end());
    return strategies;
  }

  auto selected_portfolio_handle(this const ApplicationState& self) noexcept
   -> backtest::PortfolioStoreHandle
  {
    return self.view_state_.selected_portfolio_handle();
  }

  auto selected_portfolio_if_present(this ApplicationState& self) noexcept
   -> backtest::Portfolio*
  {
    return self.store().get_portfolio_if_present(
     self.view_state_.selected_portfolio_handle());
  }

  auto selected_portfolio_if_present(this const ApplicationState& self) noexcept
   -> const backtest::Portfolio*
  {
    return self.store().get_portfolio_if_present(
     self.view_state_.selected_portfolio_handle());
  }

  auto selected_system_handle(this const ApplicationState& self) noexcept
   -> backtest::SystemStoreHandle
  {
    return self.view_state_.selected_system_handle();
  }

  auto selected_system(this const ApplicationState& self) noexcept
   -> const backtest::System&
  {
    const auto selected_system_handle =
     self.view_state_.selected_system_handle();
    return self.store().get_system(selected_system_handle);
  }

  auto selected_system(this ApplicationState& self) noexcept
   -> backtest::System&
  {
    const auto selected_system_handle =
     self.view_state_.selected_system_handle();
    return self.store().get_system(selected_system_handle);
  }

  auto selected_system_if_present(this ApplicationState& self) noexcept
   -> backtest::System*
  {
    const auto selected_system_handle =
     self.view_state_.selected_system_handle();
    return self.store().get_system_if_present(selected_system_handle);
  }

  auto selected_system_if_present(this const ApplicationState& self) noexcept
   -> const backtest::System*
  {
    const auto selected_system_handle =
     self.view_state_.selected_system_handle();
    return self.store().get_system_if_present(selected_system_handle);
  }

  auto selected_strategy_handle(this const ApplicationState& self) noexcept
   -> backtest::StrategyStoreHandle
  {
    return self.view_state_.selected_strategy_handle();
  }

  auto selected_strategy_if_present(this ApplicationState& self) noexcept
   -> backtest::Strategy*
  {
    return self.store().get_strategy_if_present(
     self.view_state_.selected_strategy_handle());
  }

  auto selected_strategy_if_present(this const ApplicationState& self) noexcept
   -> const backtest::Strategy*
  {
    return self.store().get_strategy_if_present(
     self.view_state_.selected_strategy_handle());
  }

  auto update_portfolio(this ApplicationState& self,
                        backtest::PortfolioStoreHandle handle,
                        backtest::Portfolio value) -> bool
  {
    if(!self.Workspace::update_portfolio(handle, std::move(value))) {
      return false;
    }
    self.normalize_portfolio_strategy_selection(handle);
    return true;
  }

  auto remove_portfolio(this ApplicationState& self,
                        backtest::PortfolioStoreHandle handle) -> bool
  {
    if(!self.Workspace::remove_portfolio(handle)) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto update_system(this ApplicationState& self,
                     backtest::SystemStoreHandle handle,
                     backtest::System value) -> bool
  {
    if(!self.Workspace::update_system(handle, std::move(value))) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto remove_system(this ApplicationState& self,
                     backtest::SystemStoreHandle handle) -> bool
  {
    if(!self.Workspace::remove_system(handle)) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto remove_asset(this ApplicationState& self,
                    backtest::AssetStoreHandle handle) -> bool
  {
    if(!self.Workspace::remove_asset(handle)) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto update_watchlist(this ApplicationState& self,
                        backtest::WatchlistStoreHandle handle,
                        backtest::Watchlist value) -> bool
  {
    if(!self.Workspace::update_watchlist(handle, std::move(value))) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto remove_watchlist(this ApplicationState& self,
                        backtest::WatchlistStoreHandle handle) -> bool
  {
    if(!self.Workspace::remove_watchlist(handle)) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto remove_strategy(this ApplicationState& self,
                       backtest::StrategyStoreHandle handle) -> bool
  {
    if(!self.Workspace::remove_strategy(handle)) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

  auto remove_profile(this ApplicationState& self,
                      backtest::ProfileStoreHandle handle) -> bool
  {
    if(!self.Workspace::remove_profile(handle)) {
      return false;
    }
    self.normalize_portfolio_strategy_selections();
    return true;
  }

private:
  ViewState view_state_;

  void normalize_portfolio_strategy_selection(
   this ApplicationState& self, backtest::PortfolioStoreHandle portfolio_handle)
  {
    auto& selections = self.view_state_.portfolio_strategy_selections();
    const auto* portfolio =
     self.store().get_portfolio_if_present(portfolio_handle);
    if(!portfolio) {
      selections.remove_portfolio(portfolio_handle);
      return;
    }

    const auto strategies = self.expanded_system_strategies(*portfolio).ordered;
    selections.normalize(
     portfolio_handle, strategies, [&](const auto strategy) {
       const auto* system =
        self.store().get_system_if_present(strategy.run.system_handle);
       if(!system || strategy.strategy_index >= system->strategy_count() ||
          !self.store().get_asset_if_present(strategy.run.asset_handle)) {
         return false;
       }
       return self.strategy_if_present(*system, strategy.strategy_index) &&
              self.get_profile_if_present(system->profile_handle());
     });
  }

  void normalize_portfolio_strategy_selections(this ApplicationState& self)
  {
    const auto selected_portfolio =
     self.view_state_.selected_portfolio_handle();
    if(std::ranges::find(self.document_state().portfolio_handles(),
                         selected_portfolio) ==
        self.document_state().portfolio_handles().end() ||
       !self.store().get_portfolio_if_present(selected_portfolio)) {
      self.view_state_.selected_portfolio_handle({});
    }

    const auto selected_system = self.view_state_.selected_system_handle();
    if(std::ranges::find(self.document_state().system_handles(),
                         selected_system) ==
        self.document_state().system_handles().end() ||
       !self.store().get_system_if_present(selected_system)) {
      self.view_state_.selected_system_handle({});
    }

    const auto selected_strategy = self.view_state_.selected_strategy_handle();
    if(std::ranges::find(self.document_state().strategy_handles(),
                         selected_strategy) ==
        self.document_state().strategy_handles().end() ||
       !self.store().get_strategy_if_present(selected_strategy)) {
      self.view_state_.selected_strategy_handle({});
    }

    const auto known_selections =
     self.view_state_.portfolio_strategy_selections().selections();
    for(const auto& selection : known_selections) {
      if(std::ranges::find(self.document_state().portfolio_handles(),
                           selection.portfolio_handle) ==
          self.document_state().portfolio_handles().end() ||
         !self.store().get_portfolio_if_present(selection.portfolio_handle)) {
        self.view_state_.portfolio_strategy_selections().remove_portfolio(
         selection.portfolio_handle);
      }
    }

    for(const auto portfolio_handle :
        self.document_state().portfolio_handles()) {
      self.normalize_portfolio_strategy_selection(portfolio_handle);
    }
  }
};

} // namespace pludux::apps
