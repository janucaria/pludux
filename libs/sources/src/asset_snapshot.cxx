module;

#include <cstddef>
#include <ctime>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>

export module pludux:asset_snapshot;

import :asset_series;
import :asset_history;
import :asset_quote_field_resolver;

export namespace pludux {

auto get_default_asset_field_resolver() noexcept
 -> const AssetQuoteFieldResolver&
{
  static const auto default_resolver = AssetQuoteFieldResolver{};
  return default_resolver;
}

class AssetSnapshot {
public:
  AssetSnapshot(const AssetHistory& asset_history) noexcept
  : AssetSnapshot{asset_history, get_default_asset_field_resolver()}
  {
  }

  AssetSnapshot(const AssetHistory& asset_history,
                const AssetQuoteFieldResolver& field_resolver) noexcept
  : AssetSnapshot{0, asset_history, field_resolver}
  {
  }

  AssetSnapshot(std::size_t lookback,
                const AssetHistory& asset_history,
                const AssetQuoteFieldResolver& field_resolver) noexcept
  : lookback_{lookback}
  , asset_history_{asset_history}
  , field_resolver_{field_resolver}
  {
  }

  static auto index_to_lookback(std::size_t index,
                                std::size_t history_size) noexcept
   -> std::size_t
  {
    if(index >= history_size) {
      return history_size;
    }

    return history_size - 1 - index;
  }

  static auto lookback_to_index(std::size_t lookback,
                                std::size_t history_size) noexcept
   -> std::size_t
  {
    if(lookback >= history_size) {
      return history_size;
    }

    return history_size - 1 - lookback;
  }

  auto operator[](this AssetSnapshot self, const std::string& field) noexcept
   -> double
  {
    return self.data(field);
  }

  auto operator[](this AssetSnapshot self, std::size_t lookback) noexcept
   -> AssetSnapshot
  {
    if(lookback == 0)
      return self;
    const auto total = lookback >= self.size() ? self.asset_history_.size()
                                               : self.lookback_ + lookback;
    return AssetSnapshot{total, self.asset_history_, self.field_resolver_};
  }

  auto at_open(this AssetSnapshot self) noexcept -> AssetSnapshot
  {
    self.open_only_ = true;
    return self;
  }

  bool open_only() const noexcept
  {
    return open_only_;
  }

  auto lookback(this AssetSnapshot self) noexcept -> std::size_t
  {
    return self.lookback_;
  }

  auto index(this AssetSnapshot self) noexcept -> std::size_t
  {
    return lookback_to_index(self.lookback_, self.asset_history_.size());
  }

  auto size(this AssetSnapshot self) noexcept -> std::size_t
  {
    if(self.lookback_ >= self.asset_history_.size()) {
      return 0;
    }

    return self.asset_history_.size() - self.lookback_;
  }

  auto contains(this AssetSnapshot self, const std::string& field) noexcept
   -> bool
  {
    return self.asset_history_.contains(field);
  }

  auto datetime(this AssetSnapshot self) noexcept -> double
  {
    return self.field_resolver_.get_datetimes(
     self.asset_history_)[self.data_index_()];
  }

  auto open(this AssetSnapshot self) noexcept -> double
  {
    return self.field_resolver_.get_opens(
     self.asset_history_)[self.data_index_()];
  }

  auto high(this AssetSnapshot self) noexcept -> double
  {
    if(self.open_only_)
      return std::numeric_limits<double>::quiet_NaN();
    return self.field_resolver_.get_highs(
     self.asset_history_)[self.data_index_()];
  }

  auto low(this AssetSnapshot self) noexcept -> double
  {
    if(self.open_only_)
      return std::numeric_limits<double>::quiet_NaN();
    return self.field_resolver_.get_lows(
     self.asset_history_)[self.data_index_()];
  }

  auto close(this AssetSnapshot self) noexcept -> double
  {
    if(self.open_only_)
      return std::numeric_limits<double>::quiet_NaN();
    return self.field_resolver_.get_closes(
     self.asset_history_)[self.data_index_()];
  }

  auto volume(this AssetSnapshot self) noexcept -> double
  {
    if(self.open_only_)
      return std::numeric_limits<double>::quiet_NaN();
    return self.field_resolver_.get_volumes(
     self.asset_history_)[self.data_index_()];
  }

  auto data(this AssetSnapshot self, const std::string& field) noexcept
   -> double
  {
    if(self.open_only_)
      return std::numeric_limits<double>::quiet_NaN();
    return self.asset_history_[field][self.data_index_()];
  }

private:
  std::size_t lookback_;
  bool open_only_{};
  const AssetHistory& asset_history_;
  const AssetQuoteFieldResolver& field_resolver_;

  auto data_index_(this AssetSnapshot self) noexcept -> std::size_t
  {
    return lookback_to_index(self.lookback_, self.asset_history_.size());
  }
};

} // namespace pludux
