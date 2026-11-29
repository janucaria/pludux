module;

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

export module pludux.backtest:watchlist;

import :store_handle;

export namespace pludux::backtest {

enum class WatchlistEventAction { Add, Remove };

struct WatchlistEvent {
  double datetime;
  AssetStoreHandle asset_handle;
  WatchlistEventAction action;

  auto operator==(const WatchlistEvent&) const noexcept -> bool = default;
};

class Watchlist {
public:
  Watchlist() = default;

  Watchlist(std::string name,
            std::vector<AssetStoreHandle> asset_handles = {},
            std::vector<WatchlistEvent> events = {})
  : name_{std::move(name)}
  , events_{std::move(events)}
  {
    if(std::ranges::any_of(events_, [](const auto& event) {
         return !std::isfinite(event.datetime);
       })) {
      throw std::invalid_argument{"Watchlist events require a finite date"};
    }
    std::ranges::stable_sort(events_, {}, &WatchlistEvent::datetime);
    this->asset_handles(std::move(asset_handles));
  }

  auto operator==(const Watchlist&) const noexcept -> bool = default;

  auto name(this const Watchlist& self) noexcept -> const std::string&
  {
    return self.name_;
  }

  void name(this Watchlist& self, std::string value) noexcept
  {
    self.name_ = std::move(value);
  }

  auto asset_handles(this const Watchlist& self) noexcept
   -> const std::vector<AssetStoreHandle>&
  {
    return self.asset_handles_;
  }

  void asset_handles(this Watchlist& self, std::vector<AssetStoreHandle> value)
  {
    auto members = std::vector<AssetStoreHandle>{};
    for(const auto handle : value) {
      if(std::ranges::find(members, handle) != members.end()) {
        throw std::invalid_argument{
         "Watchlist cannot contain duplicate assets"};
      }
      members.push_back(handle);
    }
    auto all_assets = members;
    auto changed_today = std::vector<AssetStoreHandle>{};
    auto previous_date = 0.0;
    for(const auto& event : self.events_) {
      if(event.datetime != previous_date) {
        changed_today.clear();
        previous_date = event.datetime;
      }
      if(std::ranges::find(changed_today, event.asset_handle) !=
         changed_today.end()) {
        throw std::invalid_argument{
         "An Asset can have only one Watchlist event on the same date"};
      }
      changed_today.push_back(event.asset_handle);
      const auto member = std::ranges::find(members, event.asset_handle);
      if(event.action == WatchlistEventAction::Add) {
        if(member != members.end()) {
          throw std::invalid_argument{"Cannot add an active Watchlist Asset"};
        }
        members.push_back(event.asset_handle);
        if(std::ranges::find(all_assets, event.asset_handle) == all_assets.end()) {
          all_assets.push_back(event.asset_handle);
        }
      } else {
        if(member == members.end()) {
          throw std::invalid_argument{
           "Cannot remove an inactive Watchlist Asset"};
        }
        members.erase(member);
      }
    }
    self.asset_handles_ = std::move(value);
    self.all_asset_handles_ = std::move(all_assets);
  }

  auto events(this const Watchlist& self) noexcept
   -> const std::vector<WatchlistEvent>&
  {
    return self.events_;
  }

  auto all_asset_handles(this const Watchlist& self) noexcept
   -> const std::vector<AssetStoreHandle>&
  {
    return self.all_asset_handles_;
  }

  auto equivalent_rules(this const Watchlist& self,
                        const Watchlist& other) noexcept -> bool
  {
    return self.asset_handles_ == other.asset_handles_ &&
           self.events_ == other.events_;
  }

private:
  std::string name_;
  std::vector<AssetStoreHandle> asset_handles_;
  std::vector<WatchlistEvent> events_;
  std::vector<AssetStoreHandle> all_asset_handles_;
};

} // namespace pludux::backtest
