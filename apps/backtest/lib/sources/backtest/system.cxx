module;

#include <map>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

export module pludux.backtest:system;

import :strategy_setup;
import :store_handle;
import :strategy_performance;

export namespace pludux::backtest {

class System {
public:
  using ExternalBindings = std::map<std::string, AssetStoreHandle>;

  System() = default;

  System(std::string name,
         WatchlistStoreHandle watchlist_handle,
         ProfileStoreHandle profile_handle,
         StrategyPerformanceConfig strategy_performance,
         StrategySetup main_setup,
         std::vector<SystemAlternateStrategy> alternate_strategies = {},
         CallStoreHandle call_handle = {})
  : name_{std::move(name)}
  , watchlist_handle_{std::move(watchlist_handle)}
  , profile_handle_{profile_handle}
  , strategy_performance_{std::move(strategy_performance)}
  , main_setup_{std::move(main_setup)}
  , alternate_strategies_{std::move(alternate_strategies)}
  , call_handle_{call_handle}
  {
    strategy_performance_.validate();
  }

  auto operator==(this const System& self, const System& other) noexcept -> bool
  {
    return self.name_ == other.name_ && self.equivalent_rules(other);
  }

  auto name(this const System& self) noexcept -> const std::string&
  {
    return self.name_;
  }

  void name(this System& self, std::string new_name) noexcept
  {
    self.name_ = std::move(new_name);
  }

  auto watchlist_handle(this const System& self) noexcept
   -> WatchlistStoreHandle
  {
    return self.watchlist_handle_;
  }

  void watchlist_handle(this System& self,
                        WatchlistStoreHandle new_watchlist_handle) noexcept
  {
    self.watchlist_handle_ = std::move(new_watchlist_handle);
  }

  auto strategy_performance(this const System& self) noexcept
   -> const StrategyPerformanceConfig&
  {
    return self.strategy_performance_;
  }

  void strategy_performance(this System& self, StrategyPerformanceConfig value)
  {
    value.validate();
    self.strategy_performance_ = std::move(value);
  }

  auto main_setup(this auto& self) noexcept -> auto&
  {
    return self.main_setup_;
  }

  auto profile_handle(this const System& self) noexcept -> ProfileStoreHandle
  {
    return self.profile_handle_;
  }

  void profile_handle(this System& self, ProfileStoreHandle handle) noexcept
  {
    self.profile_handle_ = handle;
  }

  auto alternate_strategies(this const System& self) noexcept
   -> const std::vector<SystemAlternateStrategy>&
  {
    return self.alternate_strategies_;
  }

  auto alternate_strategies(this System& self) noexcept
   -> std::vector<SystemAlternateStrategy>&
  {
    return self.alternate_strategies_;
  }

  void alternate_strategies(this System& self,
                            std::vector<SystemAlternateStrategy> value) noexcept
  {
    self.alternate_strategies_ = std::move(value);
  }

  auto strategy_count(this const System& self) noexcept -> std::size_t
  {
    return 1 + self.alternate_strategies_.size();
  }

  auto strategy_setup(this auto& self, std::size_t index) -> auto&
  {
    return index == 0 ? self.main_setup_
                      : self.alternate_strategies_.at(index - 1).setup();
  }

  auto strategy_handle(this const System& self, std::size_t index)
   -> StrategyStoreHandle
  {
    return self.strategy_setup(index).strategy_handle();
  }

  CallStoreHandle call_handle(this const System& self) noexcept
  {
    return self.call_handle_;
  }

  void call_handle(this System& self, CallStoreHandle handle) noexcept
  {
    self.call_handle_ = handle;
  }

  auto external_bindings(this auto& self) noexcept -> auto&
  {
    return self.external_bindings_;
  }

  auto equivalent_rules(this const System& self, const System& other) noexcept
   -> bool
  {
    return self.watchlist_handle() == other.watchlist_handle() &&
           self.profile_handle_ == other.profile_handle_ &&
           self.strategy_performance_ == other.strategy_performance_ &&
           self.call_handle_ == other.call_handle_ &&
           self.external_bindings_ == other.external_bindings_ &&
           self.main_setup_ == other.main_setup_ &&
           self.alternate_strategies_ == other.alternate_strategies_;
  }

private:
  std::string name_;

  WatchlistStoreHandle watchlist_handle_;
  ProfileStoreHandle profile_handle_;
  StrategyPerformanceConfig strategy_performance_;
  StrategySetup main_setup_;
  std::vector<SystemAlternateStrategy> alternate_strategies_;
  CallStoreHandle call_handle_;
  ExternalBindings external_bindings_;
};

} // namespace pludux::backtest
