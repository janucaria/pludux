module;

#include <map>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <queue>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

export module pludux.backtest:workspace;

import pludux;
import :asset;
import :backtest_runner;
import :broker;
import :calls;
import :entry_filter_method_context;
import :market;
import :portfolio;
import :portfolio_runner;
import :profile;
import :store_handle;
import :strategy;
import :system;
import :watchlist;
import :call_node;
import :document_state;
import :external_asset_data;
import :extern_field_node;
import :store;
import :strategy_inputs;

export namespace pludux::backtest {

class Workspace {
public:
  Workspace() = default;

  Workspace(Store store, DocumentState document_state)
  : store_{std::move(store)}
  , document_state_{std::move(document_state)}
  {
  }

  static auto resource_name_key(std::string_view name) noexcept
   -> std::string_view
  {
    constexpr auto whitespace = std::string_view{" \t\r\n\f\v"};
    const auto start = name.find_first_not_of(whitespace);
    if(start == std::string_view::npos) {
      return "Unnamed";
    }
    return name.substr(start, name.find_last_not_of(whitespace) - start + 1);
  }

  template<typename Handle>
  auto checked_resource_name(this const Workspace& self,
                             std::string_view name,
                             Handle current = {}) -> std::string
  {
    const auto key = resource_name_key(name);
    if(self.find_resource_name<Handle>(key, current)) {
      throw std::invalid_argument{std::format(
       "The name '{}' is already in use. Choose a different name.", key)};
    }
    return std::string{key};
  }

  template<typename Handle>
  auto copy_resource_name(this const Workspace& self, std::string_view name)
   -> std::string
  {
    const auto base = std::format("{} Copy", resource_name_key(name));
    auto candidate = base;
    for(auto suffix = std::size_t{2};
        self.find_resource_name<Handle>(candidate);
        ++suffix) {
      candidate = std::format("{} {}", base, suffix);
    }
    return candidate;
  }

  template<typename Handle>
  auto duplicate_resource_names(this const Workspace& self)
   -> std::set<std::string, std::less<>>
  {
    auto seen = std::set<std::string_view>{};
    auto duplicates = std::set<std::string, std::less<>>{};
    for(const auto handle : self.named_handles(Handle{})) {
      if(const auto* resource = self.named_resource(handle)) {
        const auto key = resource_name_key(resource->name());
        if(!seen.insert(key).second) {
          duplicates.emplace(key);
        }
      }
    }
    return duplicates;
  }

  bool has_duplicate_resource_names(this const Workspace& self)
  {
    return self.has_duplicate_names<backtest::AssetStoreHandle,
                                    backtest::CallStoreHandle,
                                    backtest::WatchlistStoreHandle,
                                    backtest::StrategyStoreHandle,
                                    backtest::ProfileStoreHandle,
                                    backtest::SystemStoreHandle,
                                    backtest::MarketStoreHandle,
                                    backtest::BrokerStoreHandle,
                                    backtest::PortfolioStoreHandle>();
  }

  auto store(this const Workspace& self) noexcept -> const backtest::Store&
  {
    return self.store_;
  }

  auto store(this Workspace& self) noexcept -> backtest::Store&
  {
    return self.store_;
  }

  auto document_state(this const Workspace& self) noexcept
   -> const DocumentState&
  {
    return self.document_state_;
  }

  auto expanded_strategy_runs(this const Workspace& self,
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

  auto get_portfolio_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::PortfolioStoreHandle>&
  {
    return self.document_state_.portfolio_handles();
  }

  auto get_portfolio_handles(this Workspace& self) noexcept
   -> std::vector<backtest::PortfolioStoreHandle>&
  {
    return self.document_state_.portfolio_handles();
  }

  void reorder_list_portfolio(this Workspace& self,
                              std::size_t from_index,
                              std::size_t to_index) noexcept
  {
    self.document_state_.reorder_portfolio_handle(from_index, to_index);
  }

  auto add_portfolio(this Workspace& self, backtest::Portfolio portfolio)
   -> std::optional<backtest::PortfolioStoreHandle>
  {
    portfolio.name(self.checked_resource_name<backtest::PortfolioStoreHandle>(
     portfolio.name()));
    const auto handle = self.store_.add_portfolio(std::move(portfolio));
    if(handle) {
      self.document_state_.add_portfolio_handle(*handle);
      self.store_.add_portfolio_results(*handle, {});
    }
    return handle;
  }

  auto get_portfolio(this const Workspace& self,
                     backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::Portfolio&
  {
    return self.store_.get_portfolio(handle);
  }

  auto get_portfolio(this Workspace& self,
                     backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::Portfolio&
  {
    return self.store_.get_portfolio(handle);
  }

  auto get_portfolio_if_present(this const Workspace& self,
                                backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::Portfolio*
  {
    return self.store_.get_portfolio_if_present(handle);
  }

  auto get_portfolio_if_present(this Workspace& self,
                                backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::Portfolio*
  {
    return self.store_.get_portfolio_if_present(handle);
  }

  auto update_portfolio(this Workspace& self,
                        backtest::PortfolioStoreHandle handle,
                        backtest::Portfolio portfolio) -> bool
  {
    if(!self.get_portfolio_if_present(handle)) {
      return false;
    }
    portfolio.name(self.checked_resource_name(portfolio.name(), handle));
    if(!self.store_.update_portfolio(handle, std::move(portfolio))) {
      return false;
    }
    self.reset_portfolio(handle);
    return true;
  }

  auto rerun_portfolio(this Workspace& self,
                       backtest::PortfolioStoreHandle handle) -> bool
  {
    if(!self.store_.get_portfolio_if_present(handle)) {
      return false;
    }
    self.reset_portfolio(handle);
    return true;
  }

  auto remove_portfolio(this Workspace& self,
                        backtest::PortfolioStoreHandle handle) -> bool
  {
    if(!self.store_.remove_portfolio(handle)) {
      return false;
    }
    self.document_state_.remove_portfolio_handle(handle);
    self.store_.remove_portfolio_results(handle);
    return true;
  }

  auto get_system_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::SystemStoreHandle>&
  {
    return self.document_state_.system_handles();
  }

  auto get_system_handles(this Workspace& self) noexcept
   -> std::vector<backtest::SystemStoreHandle>&
  {
    return self.document_state_.system_handles();
  }

  void reorder_list_system(this Workspace& self,
                           std::size_t from_index,
                           std::size_t to_index)
  {
    self.document_state_.reorder_system_handle(from_index, to_index);
  }

  auto add_system(this Workspace& self, backtest::System system)
   -> std::optional<backtest::SystemStoreHandle>
  {
    system.name(
     self.checked_resource_name<backtest::SystemStoreHandle>(system.name()));
    const auto handle_opt = self.store_.add_system(std::move(system));
    if(handle_opt) {
      self.document_state_.add_system_handle(*handle_opt);
    }
    return handle_opt;
  }

  auto get_system(this const Workspace& self,
                  backtest::SystemStoreHandle handle) noexcept
   -> const backtest::System&
  {
    return self.store_.get_system(handle);
  }

  auto get_system(this Workspace& self,
                  backtest::SystemStoreHandle handle) noexcept
   -> backtest::System&
  {
    return self.store_.get_system(handle);
  }

  auto get_system_if_present(this const Workspace& self,
                             backtest::SystemStoreHandle handle) noexcept
   -> const backtest::System*
  {
    return self.store_.get_system_if_present(handle);
  }

  auto get_system_if_present(this Workspace& self,
                             backtest::SystemStoreHandle handle) noexcept
   -> backtest::System*
  {
    return self.store_.get_system_if_present(handle);
  }

  auto update_system(this Workspace& self,
                     backtest::SystemStoreHandle handle,
                     backtest::System system) -> bool
  {
    if(!self.get_system_if_present(handle)) {
      return false;
    }
    system.name(self.checked_resource_name(system.name(), handle));
    if(self.store_.update_system(handle, std::move(system))) {
      self.reset_system(handle);
      return true;
    }

    return false;
  }

  auto remove_system(this Workspace& self, backtest::SystemStoreHandle handle)
   -> bool
  {
    if(self.store_.remove_system(handle)) {
      self.document_state_.remove_system_handle(handle);

      // Portfolios deliberately retain the missing handle for repair, but
      // their results were produced with the removed System.
      self.reset_system(handle);

      return true;
    }
    return false;
  }

  auto get_asset_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::AssetStoreHandle>&
  {
    return self.document_state_.asset_handles();
  }

  void reorder_list_asset(this Workspace& self,
                          std::size_t from_index,
                          std::size_t to_index)
  {
    self.document_state_.reorder_asset_handle(from_index, to_index);
  }

  void add_asset(this Workspace& self, backtest::Asset asset)
  {
    asset.name(
     self.checked_resource_name<backtest::AssetStoreHandle>(asset.name()));
    const auto handle_opt = self.store_.add_asset(std::move(asset));
    if(handle_opt) {
      self.document_state_.add_asset_handle(*handle_opt);
    }
  }

  void import_asset(this Workspace& self, backtest::Asset asset)
  {
    if(const auto handle =
        self.find_resource_name<backtest::AssetStoreHandle>(asset.name())) {
      const auto& existing = self.get_asset(*handle);
      auto fields = existing.field_resolver();
      fields.datetime_field(asset.field_resolver().datetime_field());
      asset.field_resolver(std::move(fields));
      asset.name(existing.name());
      self.update_asset(*handle, std::move(asset));
      return;
    }
    self.add_asset(std::move(asset));
  }

  auto get_asset(this const Workspace& self,
                 backtest::AssetStoreHandle handle) noexcept
   -> const backtest::Asset&
  {
    return self.store_.get_asset(handle);
  }

  auto get_asset_if_present(this const Workspace& self,
                            backtest::AssetStoreHandle handle) noexcept
   -> const backtest::Asset*
  {
    return self.store_.get_asset_if_present(handle);
  }

  auto update_asset(this Workspace& self,
                    backtest::AssetStoreHandle handle,
                    backtest::Asset edit_asset) -> bool
  {
    const auto& asset = self.get_asset_if_present(handle);
    if(!asset) {
      return false;
    }

    edit_asset.name(self.checked_resource_name(edit_asset.name(), handle));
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

  auto remove_asset(this Workspace& self, backtest::AssetStoreHandle handle)
   -> bool
  {
    if(self.store_.remove_asset(handle)) {
      self.document_state_.remove_asset_handle(handle);
      self.external_asset_timestamps_.erase(handle.slot_index());
      self.call_bindings_.clear();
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

      return true;
    }

    return false;
  }

  auto get_watchlist_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::WatchlistStoreHandle>&
  {
    return self.document_state_.watchlist_handles();
  }

  void reorder_list_watchlist(this Workspace& self,
                              std::size_t from_index,
                              std::size_t to_index)
  {
    self.document_state_.reorder_watchlist_handle(from_index, to_index);
  }

  auto add_watchlist(this Workspace& self, backtest::Watchlist watchlist)
   -> std::optional<backtest::WatchlistStoreHandle>
  {
    watchlist.name(self.checked_resource_name<backtest::WatchlistStoreHandle>(
     watchlist.name()));
    const auto handle = self.store_.add_watchlist(std::move(watchlist));
    if(handle) {
      self.document_state_.add_watchlist_handle(*handle);
    }
    return handle;
  }

  auto get_watchlist(this const Workspace& self,
                     backtest::WatchlistStoreHandle handle) noexcept
   -> const backtest::Watchlist&
  {
    return self.store_.get_watchlist(handle);
  }

  auto get_watchlist_if_present(this const Workspace& self,
                                backtest::WatchlistStoreHandle handle) noexcept
   -> const backtest::Watchlist*
  {
    return self.store_.get_watchlist_if_present(handle);
  }

  auto update_watchlist(this Workspace& self,
                        backtest::WatchlistStoreHandle handle,
                        backtest::Watchlist watchlist) -> bool
  {
    const auto* existing = self.store_.get_watchlist_if_present(handle);
    if(!existing) {
      return false;
    }
    watchlist.name(self.checked_resource_name(watchlist.name(), handle));
    const auto rules_changed = !existing->equivalent_rules(watchlist);
    if(!self.store_.update_watchlist(handle, std::move(watchlist))) {
      return false;
    }
    if(rules_changed) {
      self.reset_watchlist(handle);
    }
    return true;
  }

  auto remove_watchlist(this Workspace& self,
                        backtest::WatchlistStoreHandle handle) -> bool
  {
    if(!self.store_.remove_watchlist(handle)) {
      return false;
    }
    self.document_state_.remove_watchlist_handle(handle);
    self.reset_watchlist(handle);
    return true;
  }

  auto get_strategy_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::StrategyStoreHandle>&
  {
    return self.document_state_.strategy_handles();
  }

  void reorder_list_strategy(this Workspace& self,
                             std::size_t from_index,
                             std::size_t to_index)
  {
    self.document_state_.reorder_strategy_handle(from_index, to_index);
  }

  void add_strategy(this Workspace& self, backtest::Strategy strategy)
  {
    strategy.name(self.checked_resource_name<backtest::StrategyStoreHandle>(
     strategy.name()));
    const auto handle_opt = self.store_.add_strategy(std::move(strategy));
    if(handle_opt) {
      self.document_state_.add_strategy_handle(*handle_opt);
    }
  }

  auto get_strategy(this const Workspace& self,
                    backtest::StrategyStoreHandle handle) noexcept
   -> const backtest::Strategy&
  {
    return self.store_.get_strategy(handle);
  }

  auto get_strategy_if_present(this const Workspace& self,
                               backtest::StrategyStoreHandle handle) noexcept
   -> const backtest::Strategy*
  {
    return self.store_.get_strategy_if_present(handle);
  }

  auto update_strategy(this Workspace& self,
                       backtest::StrategyStoreHandle handle,
                       backtest::Strategy edit_strategy) -> bool
  {
    const auto& strategy = self.get_strategy_if_present(handle);
    if(!strategy) {
      return false;
    }

    edit_strategy.name(
     self.checked_resource_name(edit_strategy.name(), handle));
    const auto rules_changed = !strategy->equivalent_rules(edit_strategy);

    if(self.store_.update_strategy(handle, std::move(edit_strategy))) {
      // This happens while an EditCommand is still working on its candidate
      // state, so both the Strategy and dependent stored input values
      // participate in the same StateDiff used by undo and redo.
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

  auto remove_strategy(this Workspace& self,
                       backtest::StrategyStoreHandle handle) -> bool
  {
    if(self.store_.remove_strategy(handle)) {
      self.document_state_.remove_strategy_handle(handle);
      self.strategy_call_requirements_.erase(handle.slot_index());
      self.strategy_external_fields_.erase(handle.slot_index());

      self.reset_systems_referencing_strategy(handle);

      return true;
    }

    return false;
  }

  auto get_market_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::MarketStoreHandle>&
  {
    return self.document_state_.market_handles();
  }

  void reorder_list_market(this Workspace& self,
                           std::size_t from_index,
                           std::size_t to_index)
  {
    self.document_state_.reorder_market_handle(from_index, to_index);
  }

  void add_market(this Workspace& self, backtest::Market market)
  {
    if(!market.tick_rules_valid()) {
      throw std::invalid_argument{"Invalid Market price tick rules"};
    }
    market.name(
     self.checked_resource_name<backtest::MarketStoreHandle>(market.name()));
    const auto handle_opt = self.store_.add_market(std::move(market));
    if(handle_opt) {
      self.document_state_.add_market_handle(*handle_opt);
    }
  }

  auto get_market(this const Workspace& self,
                  backtest::MarketStoreHandle handle) noexcept
   -> const backtest::Market&
  {
    return self.store_.get_market(handle);
  }

  auto get_market_if_present(this const Workspace& self,
                             backtest::MarketStoreHandle handle) noexcept
   -> const backtest::Market*
  {
    return self.store_.get_market_if_present(handle);
  }

  auto update_market(this Workspace& self,
                     backtest::MarketStoreHandle handle,
                     backtest::Market edit_market) -> bool
  {
    const auto& market = self.get_market_if_present(handle);
    if(!market) {
      return false;
    }
    if(!edit_market.tick_rules_valid()) {
      throw std::invalid_argument{"Invalid Market price tick rules"};
    }

    edit_market.name(self.checked_resource_name(edit_market.name(), handle));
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

  auto remove_market(this Workspace& self, backtest::MarketStoreHandle handle)
   -> bool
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

  auto get_broker_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::BrokerStoreHandle>&
  {
    return self.document_state_.broker_handles();
  }

  void reorder_list_broker(this Workspace& self,
                           std::size_t from_index,
                           std::size_t to_index)
  {
    self.document_state_.reorder_broker_handle(from_index, to_index);
  }

  void add_broker(this Workspace& self, backtest::Broker broker)
  {
    broker.name(
     self.checked_resource_name<backtest::BrokerStoreHandle>(broker.name()));
    const auto handle_opt = self.store_.add_broker(std::move(broker));
    if(handle_opt) {
      self.document_state_.add_broker_handle(*handle_opt);
    }
  }

  auto get_broker(this const Workspace& self,
                  backtest::BrokerStoreHandle handle) noexcept
   -> const backtest::Broker&
  {
    return self.store_.get_broker(handle);
  }

  auto get_broker_if_present(this const Workspace& self,
                             backtest::BrokerStoreHandle handle) noexcept
   -> const backtest::Broker*
  {
    return self.store_.get_broker_if_present(handle);
  }

  auto update_broker(this Workspace& self,
                     backtest::BrokerStoreHandle handle,
                     backtest::Broker edit_broker) -> bool
  {
    const auto& broker = self.get_broker_if_present(handle);
    if(!broker) {
      return false;
    }

    edit_broker.name(self.checked_resource_name(edit_broker.name(), handle));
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

  auto remove_broker(this Workspace& self, backtest::BrokerStoreHandle handle)
   -> bool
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

  auto get_profile_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::ProfileStoreHandle>&
  {
    return self.document_state_.profile_handles();
  }

  void reorder_list_profile(this Workspace& self,
                            std::size_t from_index,
                            std::size_t to_index)
  {
    self.document_state_.reorder_profile_handle(from_index, to_index);
  }

  void add_profile(this Workspace& self, backtest::Profile profile)
  {
    profile.name(
     self.checked_resource_name<backtest::ProfileStoreHandle>(profile.name()));
    const auto handle_opt = self.store_.add_profile(std::move(profile));
    if(handle_opt) {
      self.document_state_.add_profile_handle(*handle_opt);
    }
  }

  auto get_profile(this const Workspace& self,
                   backtest::ProfileStoreHandle handle) noexcept
   -> const backtest::Profile&
  {
    return self.store_.get_profile(handle);
  }

  auto get_profile_if_present(this const Workspace& self,
                              backtest::ProfileStoreHandle handle) noexcept
   -> const backtest::Profile*
  {
    return self.store_.get_profile_if_present(handle);
  }

  auto update_profile(this Workspace& self,
                      backtest::ProfileStoreHandle handle,
                      backtest::Profile edit_profile) -> bool
  {
    const auto& profile = self.get_profile_if_present(handle);
    if(!profile) {
      return false;
    }

    edit_profile.name(self.checked_resource_name(edit_profile.name(), handle));
    const auto reset_backtests = !profile->equivalent_rules(edit_profile);
    if(self.store_.update_profile(handle, std::move(edit_profile))) {
      if(reset_backtests) {
        self.reset_systems_referencing_profile(handle);
      }

      return true;
    }

    return false;
  }

  auto remove_profile(this Workspace& self, backtest::ProfileStoreHandle handle)
   -> bool
  {
    if(self.store_.remove_profile(handle)) {
      self.document_state_.remove_profile_handle(handle);

      self.reset_systems_referencing_profile(handle);

      return true;
    }

    return false;
  }

  auto get_portfolio_results(this const Workspace& self,
                             backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::PortfolioResults&
  {
    return self.store_.get_portfolio_results(handle);
  }

  auto get_portfolio_results(this Workspace& self,
                             backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::PortfolioResults&
  {
    return self.store_.get_portfolio_results(handle);
  }

  auto get_portfolio_results_if_present(
   this const Workspace& self, backtest::PortfolioStoreHandle handle) noexcept
   -> const backtest::PortfolioResults*
  {
    return self.store_.get_portfolio_results_if_present(handle);
  }

  auto get_portfolio_results_if_present(
   this Workspace& self, backtest::PortfolioStoreHandle handle) noexcept
   -> backtest::PortfolioResults*
  {
    return self.store_.get_portfolio_results_if_present(handle);
  }

  auto update_portfolio_results(this Workspace& self,
                                backtest::PortfolioStoreHandle handle,
                                backtest::PortfolioResults results) -> bool
  {
    return self.store_.update_portfolio_results(handle, std::move(results));
  }

  void reset_all_portfolios(this Workspace& self)
  {
    for(const auto handle : self.document_state_.portfolio_handles()) {
      self.reset_portfolio(handle);
    }
  }

  void sync_setup_inputs(
   this Workspace& self,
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

  auto get_call_handles(this const Workspace& self) noexcept
   -> const std::vector<backtest::CallStoreHandle>&
  {
    return self.document_state_.call_handles();
  }

  auto get_call_if_present(this const Workspace& self,
                           backtest::CallStoreHandle handle) noexcept
   -> const backtest::Call*
  {
    return self.store_.get_call_if_present(handle);
  }

  auto add_call(this Workspace& self, backtest::Call call)
   -> std::optional<backtest::CallStoreHandle>
  {
    call.name(
     self.checked_resource_name<backtest::CallStoreHandle>(call.name()));
    const auto handle = self.store_.add_call(std::move(call));
    if(handle)
      self.document_state_.add_call_handle(*handle);
    return handle;
  }

  bool update_call(this Workspace& self,
                   backtest::CallStoreHandle handle,
                   backtest::Call call)
  {
    const auto* previous = self.get_call_if_present(handle);
    if(!previous)
      return false;
    call.name(self.checked_resource_name(call.name(), handle));
    if(*previous == call)
      return false;
    const auto records_changed = !previous->same_records(call);
    if(!self.store_.update_call(handle, std::move(call)))
      return false;
    if(records_changed) {
      std::erase_if(self.call_bindings_, [&](const auto& binding) {
        return binding.key.call == handle;
      });
      for(const auto portfolio : self.get_portfolio_handles()) {
        if(self.portfolio_selects_call(portfolio, handle))
          self.reset_portfolio(portfolio);
      }
    }
    return true;
  }

  bool call_in_use(this const Workspace& self,
                   backtest::CallStoreHandle handle) noexcept
  {
    return std::ranges::any_of(
     self.get_system_handles(), [&](const auto system) {
       const auto* configured = self.get_system_if_present(system);
       return configured && configured->call_handle() == handle;
     });
  }

  bool remove_call(this Workspace& self, backtest::CallStoreHandle handle)
  {
    if(self.call_in_use(handle) || !self.store_.remove_call(handle))
      return false;
    self.document_state_.remove_call_handle(handle);
    std::erase_if(self.call_bindings_, [&](const auto& binding) {
      return binding.key.call == handle;
    });
    return true;
  }

  // Apply only the Calls arena and its metadata while runners for other
  // Portfolios keep their references to the rest of the store.
  auto apply_call_resources(
   this Workspace& self,
   std::vector<backtest::CallStoreHandle> handles,
   backtest::StoreDataResolver<backtest::Call, backtest::CallStoreHandle>
    resolver,
   std::vector<backtest::Call> resources)
   -> std::vector<backtest::PortfolioStoreHandle>
  {
    const auto records_changed = [&](const auto handle) {
      const auto* previous = self.get_call_if_present(handle);
      const auto* current = resolver.get_if_present(resources, handle);
      return previous != current &&
             (!previous || !current || !previous->same_records(*current));
    };
    auto changed = std::vector<backtest::CallStoreHandle>{};
    for(const auto handle : self.get_call_handles()) {
      if(records_changed(handle))
        changed.push_back(handle);
    }
    for(const auto handle : handles) {
      if(!self.get_call_if_present(handle) && records_changed(handle))
        changed.push_back(handle);
    }
    auto affected = std::vector<backtest::PortfolioStoreHandle>{};
    if(!changed.empty()) {
      for(const auto portfolio : self.get_portfolio_handles()) {
        if(std::ranges::any_of(changed, [&](const auto handle) {
             return self.portfolio_selects_call(portfolio, handle);
           })) {
          affected.push_back(portfolio);
        }
      }
    }
    self.document_state_.call_handles() = std::move(handles);
    self.store_.descriptor().call_resolver() = std::move(resolver);
    self.store_.arena().calls() = std::move(resources);
    std::erase_if(self.call_bindings_, [&](const auto& binding) {
      return !self.get_call_if_present(binding.key.call) ||
             std::ranges::find(changed, binding.key.call) != changed.end();
    });
    for(const auto portfolio : affected)
      self.reset_portfolio(portfolio);
    return affected;
  }

  auto call_requirements(this const Workspace& self,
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

  auto call_fields(this const Workspace& self,
                   backtest::StrategyStoreHandle handle)
   -> const std::vector<backtest::CallFieldRequirement>&
  {
    return self.call_requirements(handle).fields;
  }

  auto compiled_calls(this const Workspace& self,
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
      if(!self.get_asset_if_present(handle))
        throw std::invalid_argument{"The Watchlist contains a missing Asset"};
      key.assets.push_back(handle);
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
      auto compiled = backtest::compile_calls(
       call->records(), entry.key.assets, entry.key.setups);
      std::erase_if(compiled.outside_watchlist, [&](const auto row) {
        if(self.get_asset_if_present(call->records()[row - 1].asset_handle))
          return false;
        compiled.dangling_assets.push_back(row);
        return true;
      });
      std::ranges::sort(compiled.dangling_assets);
      entry.compiled =
       std::make_shared<const backtest::CompiledCalls>(std::move(compiled));
    } catch(const std::invalid_argument& error) {
      entry.error = error.what();
      throw;
    }
    return entry.compiled;
  }

  auto resolve_call_assets(this const Workspace& self,
                           const backtest::Call& call,
                           const backtest::CallAssetLinks& links)
   -> backtest::Call
  {
    auto records = call.records();
    for(auto& record : records) {
      if(self.get_asset_if_present(record.asset_handle))
        continue;
      const auto link = links.find(record.asset);
      if(link == links.end() || !self.get_asset_if_present(link->second))
        throw std::invalid_argument{
         std::format("Resolve Call Asset '{}' before saving", record.asset)};
      record.asset_handle = link->second;
    }
    backtest::validate_call_keys(records);
    return backtest::Call{call.name(), std::move(records)};
  }

  auto external_fields(this const Workspace& self,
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

  auto external_configuration_error(this const Workspace& self,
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

  auto compile_external_data(this const Workspace& self,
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

  auto is_system_ready(this const Workspace& self,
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
    if(!self.get_profile_if_present(ready_system.profile_handle()))
      return false;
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

  auto is_portfolio_ready(this const Workspace& self,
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

  auto strategy_if_present(this const Workspace& self,
                           const backtest::System& system,
                           std::size_t index) noexcept
   -> const backtest::Strategy*
  {
    return self.store_.get_strategy_if_present(system.strategy_handle(index));
  }

  // The workspace must outlive the runner and keep its resources stable.
  auto make_portfolio_runner(this const Workspace& self,
                             PortfolioStoreHandle handle)
   -> std::optional<PortfolioRunner>
  {
    const auto* portfolio = self.get_portfolio_if_present(handle);
    if(!portfolio || !self.is_portfolio_ready(*portfolio)) {
      return std::nullopt;
    }
    auto backtests = std::vector<backtest::PortfolioRunner::BacktestRun>{};
    auto watchlists =
     std::vector<backtest::PortfolioRunner::WatchlistBinding>{};
    const auto runs = self.expanded_strategy_runs(*portfolio);
    backtests.reserve(runs.size());
    for(const auto system_handle : portfolio->system_handles()) {
      const auto& system = self.get_system(system_handle);
      const auto& watchlist = self.get_watchlist(system.watchlist_handle());
      if(!watchlist.events().empty()) {
        watchlists.push_back({system_handle, watchlist});
      }
      const auto calls = self.compiled_calls(system);
      const auto external_data = self.compile_external_data(system);
      const auto& assets = watchlist.all_asset_handles();
      for(std::size_t i = 0; i < assets.size(); ++i) {
        const auto asset_handle = assets[i];
        backtests.emplace_back(system_handle,
                               asset_handle,
                               self.make_backtest_runner(self,
                                                         system,
                                                         asset_handle,
                                                         *portfolio,
                                                         calls.get(),
                                                         external_data,
                                                         i));
      }
    }
    return backtest::PortfolioRunner{portfolio->initial_capital(),
                                     portfolio->maximum_open_trades(),
                                     portfolio->maximum_combined_layers(),
                                     std::move(backtests),
                                     portfolio->entry_comparators(),
                                     portfolio->intrabar_path(),
                                     std::move(watchlists)};
  }

  auto make_portfolio_runner(this const Workspace&&, PortfolioStoreHandle)
   -> std::optional<PortfolioRunner> = delete;

private:
  template<typename Handle>
  auto find_resource_name(this const Workspace& self,
                          std::string_view name,
                          Handle ignored = {}) -> std::optional<Handle>
  {
    const auto key = resource_name_key(name);
    for(const auto handle : self.named_handles(Handle{})) {
      if(handle == ignored) {
        continue;
      }
      if(const auto* resource = self.named_resource(handle);
         resource && resource_name_key(resource->name()) == key) {
        return handle;
      }
    }
    return std::nullopt;
  }

  template<typename... Handles>
  bool has_duplicate_names(this const Workspace& self)
  {
    return (... || !self.duplicate_resource_names<Handles>().empty());
  }

#define PLUDUX_NAMED_RESOURCE(Resource, resource)                      \
  auto named_handles(this const Workspace& self,                       \
                     backtest::Resource##StoreHandle) noexcept         \
   -> const std::vector<backtest::Resource##StoreHandle>&              \
  {                                                                    \
    return self.document_state_.resource##_handles();                  \
  }                                                                    \
                                                                       \
  auto named_resource(this const Workspace& self,                      \
                      backtest::Resource##StoreHandle handle) noexcept \
   -> const backtest::Resource*                                        \
  {                                                                    \
    return self.store_.get_##resource##_if_present(handle);            \
  }

  PLUDUX_NAMED_RESOURCE(Asset, asset)
  PLUDUX_NAMED_RESOURCE(Call, call)
  PLUDUX_NAMED_RESOURCE(Watchlist, watchlist)
  PLUDUX_NAMED_RESOURCE(Strategy, strategy)
  PLUDUX_NAMED_RESOURCE(Profile, profile)
  PLUDUX_NAMED_RESOURCE(System, system)
  PLUDUX_NAMED_RESOURCE(Market, market)
  PLUDUX_NAMED_RESOURCE(Broker, broker)
  PLUDUX_NAMED_RESOURCE(Portfolio, portfolio)

#undef PLUDUX_NAMED_RESOURCE

  static auto make_backtest_runner(
   const Workspace& workspace,
   const backtest::System& system,
   backtest::AssetStoreHandle asset_handle,
   const backtest::Portfolio& portfolio,
   const backtest::CompiledCalls* calls,
   std::shared_ptr<const backtest::ExternalAssetData> external_data,
   std::size_t asset_index) -> backtest::BacktestRunner
  {
    const auto* asset_ptr = workspace.get_asset_if_present(asset_handle);
    const auto* market_ptr =
     workspace.get_market_if_present(portfolio.market_handle());
    const auto* broker_ptr =
     workspace.get_broker_if_present(portfolio.broker_handle());

    const auto* profile =
     workspace.get_profile_if_present(system.profile_handle());
    if(!asset_ptr || !market_ptr || !broker_ptr || !profile) {
      throw std::invalid_argument{"Incomplete Strategy in Portfolio"};
    }

    auto runner_setups =
     std::vector<backtest::BacktestRunner::CompiledStrategy>{};
    runner_setups.reserve(system.strategy_count());
    for(auto strategy_index = std::size_t{};
        strategy_index < system.strategy_count();
        ++strategy_index) {
      const auto& setup = system.strategy_setup(strategy_index);
      const auto* strategy_ptr =
       workspace.get_strategy_if_present(setup.strategy_handle());
      if(!strategy_ptr) {
        throw std::invalid_argument{"Incomplete Strategy setup in Portfolio"};
      }

      auto input_values = std::vector<double>{};
      input_values.reserve(setup.inputs().size());
      for(const auto& input : setup.inputs()) {
        input_values.emplace_back(input.value());
      }

      auto input_context = NodeToErasedMethodContext{input_values};
      auto series_methods = OrderedNamedRegistry<
       ErasedSeriesMethod<backtest::BacktestMethodContext>>{};
      for(const auto& [series_name, series_node] :
          strategy_ptr->series_nodes()) {
        series_methods.set(
         series_name,
         node_to_erased_method<backtest::BacktestMethodContext>(series_node,
                                                                input_context));
      }

      const auto make_position_rule =
       [&input_context](const backtest::Strategy::Position& position) {
         const auto compile_order =
          [&input_context](const backtest::Strategy::SignalOrder& order) {
            return backtest::BacktestRunner::PositionRule::SignalOrder{
             node_to_erased_method<backtest::BacktestMethodContext>(
              order.price(), input_context),
             order.asset_lookback()};
          };
         auto signal_exits =
          std::vector<backtest::BacktestRunner::PositionRule::SignalExitRule>{};
         signal_exits.reserve(position.exits().size());
         for(const auto& exit : position.exits()) {
           signal_exits.emplace_back(
            exit.enabled(),
            node_to_erased_method<backtest::BacktestMethodContext>(
             exit.signal(), input_context),
            compile_order(exit),
            exit.reduce());
         }
         auto take_profits =
          std::vector<backtest::BacktestRunner::PositionRule::TakeProfitRule>{};
         take_profits.reserve(position.take_profits().size());
         for(const auto& take_profit : position.take_profits()) {
           take_profits.emplace_back(
            node_to_erased_method<backtest::BacktestMethodContext>(
             take_profit.target_price(), input_context),
            take_profit.enabled(),
            take_profit.reduce());
         }
         auto stop_losses =
          std::vector<backtest::BacktestRunner::PositionRule::StopLossRule>{};
         stop_losses.reserve(position.stop_losses().size());
         for(const auto& stop_loss : position.stop_losses()) {
           stop_losses.emplace_back(
            node_to_erased_method<backtest::BacktestMethodContext>(
             stop_loss.stop_price(), input_context),
            stop_loss.enabled(),
            stop_loss.trailing(),
            stop_loss.reduce());
         }
         auto rule = backtest::BacktestRunner::PositionRule{
          node_to_erased_method<backtest::BacktestMethodContext>(
           position.entry().signal(), input_context),
          std::move(signal_exits),
          node_to_erased_method<backtest::BacktestMethodContext>(
           position.pyramiding().signal(), input_context),
          position.pyramiding().max_layers(),
          position.pyramiding().cooldown(),
          node_to_erased_method<backtest::BacktestMethodContext>(
           position.risk_distance(), input_context),
          std::move(stop_losses),
          {},
          compile_order(position.pyramiding()),
          position.pyramiding().favorable_stop_target_reference(),
          position.pyramiding().unfavorable_stop_target_reference(),
          std::move(take_profits),
          position.exits_activation(),
          position.stop_losses_activation(),
          position.take_profits_activation(),
          position.pyramiding().retrigger()};
         const auto& entry = position.entry();
         auto order = compile_order(entry);
         rule.configure_entry(std::move(order.price),
                              order.asset_lookback,
                              entry.price_exits_start());
         return rule;
       };

      auto entry_filter_conversion_context = NodeToErasedMethodContext{};
      auto entry_filter =
       node_to_erased_method<backtest::EntryFilterMethodContext>(
        setup.entry_filter(), entry_filter_conversion_context);
      const auto alternate_activation =
       strategy_index == 0
        ? backtest::AlternateStrategyActivation::Always
        : system.alternate_strategies()[strategy_index - 1].activation();
      runner_setups.emplace_back(
       std::move(series_methods),
       make_position_rule(strategy_ptr->long_position()),
       make_position_rule(strategy_ptr->short_position()),
       system.strategy_performance(),
       std::move(entry_filter),
       alternate_activation);
      runner_setups.back().asset_only_signals =
       backtest::strategy_signal_has_only_asset_inputs(*strategy_ptr);
      const auto& call_requirements =
       workspace.call_requirements(setup.strategy_handle());
      if(calls && !call_requirements.tags.empty()) {
        runner_setups.back().calls =
         calls->values.at(strategy_index).at(asset_index);
        runner_setups.back().call_table_name =
         workspace.get_call_if_present(system.call_handle())->name();
      }
    }

    return backtest::BacktestRunner{*asset_ptr,
                                    *market_ptr,
                                    *broker_ptr,
                                    *profile,
                                    std::move(runner_setups),
                                    portfolio.initial_capital(),
                                    std::move(external_data)};
  }

  bool portfolio_selects_call(this const Workspace& self,
                              backtest::PortfolioStoreHandle portfolio_handle,
                              backtest::CallStoreHandle call) noexcept
  {
    const auto* portfolio = self.get_portfolio_if_present(portfolio_handle);
    return portfolio &&
           std::ranges::any_of(
            portfolio->system_handles(), [&](const auto system_handle) {
              const auto* system = self.get_system_if_present(system_handle);
              return system && system->call_handle() == call;
            });
  }

  struct CallBindingKey {
    backtest::CallStoreHandle call;
    std::vector<backtest::CallMappings> setups;
    std::vector<backtest::AssetStoreHandle> assets;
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

  void reset_system(this Workspace& self, backtest::SystemStoreHandle handle)
  {
    for(const auto portfolio_handle :
        self.document_state_.portfolio_handles()) {
      const auto* portfolio =
       self.store_.get_portfolio_if_present(portfolio_handle);
      if(portfolio && std::ranges::find(portfolio->system_handles(), handle) !=
                       portfolio->system_handles().end()) {
        self.reset_portfolio(portfolio_handle);
      }
    }
  }

  void reset_systems_referencing_strategy(this Workspace& self,
                                          backtest::StrategyStoreHandle handle)
  {
    for(const auto system_handle : self.document_state_.system_handles()) {
      const auto* system = self.store_.get_system_if_present(system_handle);
      if(!system)
        continue;
      for(auto index = std::size_t{}; index < system->strategy_count();
          ++index) {
        if(system->strategy_handle(index) == handle) {
          self.reset_system(system_handle);
          break;
        }
      }
    }
  }

  void reset_systems_referencing_profile(this Workspace& self,
                                         backtest::ProfileStoreHandle handle)
  {
    for(const auto system_handle : self.document_state_.system_handles()) {
      const auto* system = self.get_system_if_present(system_handle);
      if(system && system->profile_handle() == handle)
        self.reset_system(system_handle);
    }
  }

  void reset_systems_referencing_asset(this Workspace& self,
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

  void reset_watchlist(this Workspace& self,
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

  void reset_portfolio(this Workspace& self,
                       backtest::PortfolioStoreHandle handle)
  {
    self.store_.update_portfolio_results(handle, {});
  }
};

} // namespace pludux::backtest
