module;

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <tuple>
#include <utility>
#include <vector>

export module pludux.backtest:document_state;

import :store_handle;

export namespace pludux::backtest {

class DocumentState {
  auto other_handles(this const DocumentState& self) noexcept
  {
    return std::tie(self.portfolio_handles_,
                    self.system_handles_,
                    self.asset_handles_,
                    self.watchlist_handles_,
                    self.strategy_handles_,
                    self.market_handles_,
                    self.broker_handles_,
                    self.profile_handles_);
  }

public:
  DocumentState() = default;

  DocumentState(std::vector<backtest::PortfolioStoreHandle> portfolio_handles,
                std::vector<backtest::SystemStoreHandle> system_handles,
                std::vector<backtest::AssetStoreHandle> asset_handles,
                std::vector<backtest::WatchlistStoreHandle> watchlist_handles,
                std::vector<backtest::StrategyStoreHandle> strategy_handles,
                std::vector<backtest::MarketStoreHandle> market_handles,
                std::vector<backtest::BrokerStoreHandle> broker_handles,
                std::vector<backtest::ProfileStoreHandle> profile_handles,
                std::vector<backtest::CallStoreHandle> call_handles = {})
  : portfolio_handles_{std::move(portfolio_handles)}
  , system_handles_{std::move(system_handles)}
  , asset_handles_{std::move(asset_handles)}
  , watchlist_handles_{std::move(watchlist_handles)}
  , strategy_handles_{std::move(strategy_handles)}
  , market_handles_{std::move(market_handles)}
  , broker_handles_{std::move(broker_handles)}
  , profile_handles_{std::move(profile_handles)}
  , call_handles_{std::move(call_handles)}
  {
  }

  bool operator==(const DocumentState&) const noexcept = default;

  bool same_other_handles(this const DocumentState& self,
                          const DocumentState& other) noexcept
  {
    return self.other_handles() == other.other_handles();
  }

#define PLUDUX_DOCUMENT_STATE_HANDLES(Resource, resource)                     \
  auto resource##_handles(this const DocumentState& self) noexcept            \
   -> const std::vector<backtest::Resource##StoreHandle>&                     \
  {                                                                           \
    return self.resource##_handles_;                                          \
  }                                                                           \
                                                                              \
  auto resource##_handles(this DocumentState& self) noexcept                  \
   -> std::vector<backtest::Resource##StoreHandle>&                           \
  {                                                                           \
    return self.resource##_handles_;                                          \
  }                                                                           \
                                                                              \
  void reorder_##resource##_handle(this DocumentState& self,                  \
                                   std::size_t from_index,                    \
                                   std::size_t to_index) noexcept             \
  {                                                                           \
    auto& handles = self.resource##_handles_;                                 \
    if(from_index >= handles.size() || to_index >= handles.size()) {          \
      return;                                                                 \
    }                                                                         \
    const auto handle = handles[from_index];                                  \
    handles.erase(handles.begin() + from_index);                              \
    handles.insert(handles.begin() + to_index, handle);                       \
  }                                                                           \
                                                                              \
  void add_##resource##_handle(                                               \
   this DocumentState& self, backtest::Resource##StoreHandle handle) noexcept \
  {                                                                           \
    self.resource##_handles_.push_back(handle);                               \
  }                                                                           \
                                                                              \
  void remove_##resource##_handle(                                            \
   this DocumentState& self, backtest::Resource##StoreHandle handle) noexcept \
  {                                                                           \
    auto& handles = self.resource##_handles_;                                 \
    const auto found = std::ranges::find(handles, handle);                    \
    if(found != handles.end()) {                                              \
      handles.erase(found);                                                   \
    }                                                                         \
  }

  PLUDUX_DOCUMENT_STATE_HANDLES(Portfolio, portfolio)
  PLUDUX_DOCUMENT_STATE_HANDLES(System, system)
  PLUDUX_DOCUMENT_STATE_HANDLES(Asset, asset)
  PLUDUX_DOCUMENT_STATE_HANDLES(Watchlist, watchlist)
  PLUDUX_DOCUMENT_STATE_HANDLES(Strategy, strategy)
  PLUDUX_DOCUMENT_STATE_HANDLES(Market, market)
  PLUDUX_DOCUMENT_STATE_HANDLES(Broker, broker)
  PLUDUX_DOCUMENT_STATE_HANDLES(Profile, profile)
  PLUDUX_DOCUMENT_STATE_HANDLES(Call, call)

#undef PLUDUX_DOCUMENT_STATE_HANDLES

private:
  std::vector<backtest::PortfolioStoreHandle> portfolio_handles_;
  std::vector<backtest::SystemStoreHandle> system_handles_;
  std::vector<backtest::AssetStoreHandle> asset_handles_;
  std::vector<backtest::WatchlistStoreHandle> watchlist_handles_;
  std::vector<backtest::StrategyStoreHandle> strategy_handles_;
  std::vector<backtest::MarketStoreHandle> market_handles_;
  std::vector<backtest::BrokerStoreHandle> broker_handles_;
  std::vector<backtest::ProfileStoreHandle> profile_handles_;
  std::vector<backtest::CallStoreHandle> call_handles_;
};

} // namespace pludux::backtest
