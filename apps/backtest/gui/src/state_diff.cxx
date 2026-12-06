module;

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>
#include <queue>
#include <ranges>
#include <string>
#include <unordered_map>
#include <vector>

export module pludux.apps.backtest.state_diff;

import pludux.backtest;

export namespace pludux::apps {

class StateDiff {
public:
  StateDiff(backtest::DocumentState document_state,
            backtest::StoreDescriptor store_descriptor,
            Patch<backtest::System> system_patch,
            Patch<backtest::Portfolio> portfolio_patch,
            Patch<backtest::Asset> asset_patch,
            Patch<backtest::Watchlist> watchlist_patch,
            Patch<backtest::Strategy> strategy_patch,
            Patch<backtest::Market> market_patch,
            Patch<backtest::Broker> broker_patch,
            Patch<backtest::Profile> profile_patch,
            Patch<backtest::PortfolioResults> portfolio_results_patch,
            Patch<backtest::Call> call_patch)
  : document_state_{std::move(document_state)}
  , store_descriptor_{std::move(store_descriptor)}
  , system_patch_{std::move(system_patch)}
  , portfolio_patch_{std::move(portfolio_patch)}
  , asset_patch_{std::move(asset_patch)}
  , watchlist_patch_{std::move(watchlist_patch)}
  , strategy_patch_{std::move(strategy_patch)}
  , market_patch_{std::move(market_patch)}
  , broker_patch_{std::move(broker_patch)}
  , profile_patch_{std::move(profile_patch)}
  , portfolio_results_patch_{std::move(portfolio_results_patch)}
  , call_patch_{std::move(call_patch)}
  {
  }

  auto empty(this const StateDiff& self,
             const backtest::Workspace& source_state) noexcept -> bool
  {
    return self.document_state_ == source_state.document_state() &&
           !self.other_resources_changed() && !changed(self.call_patch_) &&
           !changed(self.portfolio_results_patch_);
  }

  bool only_calls_changed(this const StateDiff& self,
                          const backtest::Workspace& source) noexcept
  {
    return self.document_state_.same_other_handles(source.document_state()) &&
           !self.other_resources_changed() &&
           (changed(self.call_patch_) ||
            self.document_state_.call_handles() !=
             source.document_state().call_handles());
  }

  auto apply_calls(this const StateDiff& self, backtest::Workspace& state)
   -> std::vector<backtest::PortfolioStoreHandle>
  {
    return state.apply_call_resources(
     self.document_state_.call_handles(),
     self.store_descriptor_.call_resolver(),
     self.call_patch_.apply(state.store().arena().calls()));
  }

  auto apply(this const StateDiff& self, const backtest::Workspace& old_state)
   -> backtest::Workspace
  {
    const auto& store = old_state.store();

    const auto& store_arena = store.arena();
    auto systems = self.system_patch_.apply(store_arena.systems());
    auto portfolios = self.portfolio_patch_.apply(store_arena.portfolios());
    auto assets = self.asset_patch_.apply(store_arena.assets());
    auto watchlists = self.watchlist_patch_.apply(store_arena.watchlists());
    auto strategies = self.strategy_patch_.apply(store_arena.strategies());
    auto markets = self.market_patch_.apply(store_arena.markets());
    auto brokers = self.broker_patch_.apply(store_arena.brokers());
    auto profiles = self.profile_patch_.apply(store_arena.profiles());
    auto portfolio_results =
     self.portfolio_results_patch_.apply(store_arena.portfolio_results());

    return backtest::Workspace{
     backtest::Store{
      self.store_descriptor_,
      backtest::StoreArena{std::move(systems),
                           std::move(portfolios),
                           std::move(assets),
                           std::move(watchlists),
                           std::move(strategies),
                           std::move(markets),
                           std::move(brokers),
                           std::move(profiles),
                           std::move(portfolio_results),
                           self.call_patch_.apply(store_arena.calls())}},
     self.document_state_};
  }

private:
  static bool changed(const auto& patch) noexcept
  {
    return patch.inserted_count() != 0 || patch.deleted_count() != 0;
  }

  bool other_resources_changed(this const StateDiff& self) noexcept
  {
    return changed(self.system_patch_) || changed(self.portfolio_patch_) ||
           changed(self.asset_patch_) || changed(self.strategy_patch_) ||
           changed(self.watchlist_patch_) || changed(self.market_patch_) ||
           changed(self.broker_patch_) || changed(self.profile_patch_);
  }

  backtest::DocumentState document_state_;
  backtest::StoreDescriptor store_descriptor_;

  Patch<backtest::System> system_patch_;
  Patch<backtest::Portfolio> portfolio_patch_;
  Patch<backtest::Asset> asset_patch_;
  Patch<backtest::Watchlist> watchlist_patch_;
  Patch<backtest::Strategy> strategy_patch_;
  Patch<backtest::Market> market_patch_;
  Patch<backtest::Broker> broker_patch_;
  Patch<backtest::Profile> profile_patch_;
  Patch<backtest::PortfolioResults> portfolio_results_patch_;
  Patch<backtest::Call> call_patch_;
};

auto create_state_diff(const backtest::Workspace& old_state,
                       const backtest::Workspace& new_state) -> StateDiff
{
  const auto& old_store = old_state.store();
  const auto& new_store = new_state.store();

  const auto& old_store_arena = old_store.arena();
  const auto& new_store_arena = new_store.arena();

  auto system_patch =
   diff(old_store_arena.systems(), new_store_arena.systems());
  auto portfolio_patch =
   diff(old_store_arena.portfolios(), new_store_arena.portfolios());
  auto asset_patch = diff(old_store_arena.assets(), new_store_arena.assets());
  auto watchlist_patch =
   diff(old_store_arena.watchlists(), new_store_arena.watchlists());
  auto strategy_patch = diff(old_store_arena.strategies(), new_store_arena.strategies());
  auto market_patch =
   diff(old_store_arena.markets(), new_store_arena.markets());
  auto broker_patch =
   diff(old_store_arena.brokers(), new_store_arena.brokers());
  auto profile_patch =
   diff(old_store_arena.profiles(), new_store_arena.profiles());
  auto portfolio_results_patch = diff(old_store_arena.portfolio_results(),
                                      new_store_arena.portfolio_results());

  return StateDiff{new_state.document_state(),
                   new_store.descriptor(),
                   std::move(system_patch),
                   std::move(portfolio_patch),
                   std::move(asset_patch),
                   std::move(watchlist_patch),
                   std::move(strategy_patch),
                   std::move(market_patch),
                   std::move(broker_patch),
                   std::move(profile_patch),
                   std::move(portfolio_results_patch),
                   diff(old_store_arena.calls(), new_store_arena.calls())};
}

} // namespace pludux::apps
