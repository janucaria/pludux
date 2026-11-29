#include <gtest/gtest.h>

#include <stdexcept>
#include <vector>

import pludux.backtest;

using namespace pludux::backtest;

TEST(WatchlistTest, StoresOrderedAssetsAndName)
{
  const auto first = AssetStoreHandle{1, 1};
  const auto second = AssetStoreHandle{2, 1};
  const auto watchlist = Watchlist{"Crypto", {first, second}};

  EXPECT_EQ(watchlist.name(), "Crypto");
  EXPECT_EQ(watchlist.asset_handles(),
            (std::vector<AssetStoreHandle>{first, second}));
}

TEST(WatchlistTest, AllowsEmptyConfiguration)
{
  const auto watchlist = Watchlist{"Empty"};
  EXPECT_TRUE(watchlist.asset_handles().empty());
}

TEST(WatchlistTest, RejectsDuplicateAssets)
{
  const auto asset = AssetStoreHandle{1, 1};
  EXPECT_THROW((Watchlist{"Duplicate", {asset, asset}}), std::invalid_argument);
}

TEST(WatchlistTest, NameDoesNotChangeEquivalentRules)
{
  const auto assets = std::vector<AssetStoreHandle>{{1, 1}, {2, 1}};
  EXPECT_TRUE(
   (Watchlist{"First", assets}.equivalent_rules(Watchlist{"Second", assets})));
}

TEST(WatchlistTest, SortsEventsByDateAndKeepsOrderAmongSameDateAdds)
{
  const auto initial = AssetStoreHandle{1, 1};
  const auto first_add = AssetStoreHandle{3, 1};
  const auto second_add = AssetStoreHandle{2, 1};
  const auto events =
   std::vector<WatchlistEvent>{{300.0, initial, WatchlistEventAction::Remove},
                               {200.0, first_add, WatchlistEventAction::Add},
                               {200.0, second_add, WatchlistEventAction::Add},
                               {400.0, initial, WatchlistEventAction::Add}};
  const auto watchlist = Watchlist{"Dated", {initial}, events};

  EXPECT_EQ(watchlist.events(),
            (std::vector{events[1], events[2], events[0], events[3]}));
  EXPECT_EQ(watchlist.all_asset_handles(),
            (std::vector{initial, first_add, second_add}));
  EXPECT_FALSE(watchlist.equivalent_rules(Watchlist{"Dated", {initial}}));
}
