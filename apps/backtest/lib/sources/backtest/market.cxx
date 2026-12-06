module;

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

export module pludux.backtest:market;

export namespace pludux::backtest {

struct PriceTickBand {
  double threshold{};
  double tick_size{};

  auto operator==(const PriceTickBand&) const noexcept -> bool = default;
};

class Market {
public:
  Market()
  : Market{""}
  {
  }

  Market(std::string name)
  : Market{name, 1.0, 1.0}
  {
  }

  Market(std::string name, double min_order_quantity)
  : Market{name, min_order_quantity, min_order_quantity}
  {
  }

  Market(std::string name, double min_order_quantity, double quantity_step)
  : name_{std::move(name)}
  , min_order_quantity_{min_order_quantity}
  , quantity_step_{quantity_step}
  {
  }

  auto operator==(const Market&) const noexcept -> bool = default;

  auto name(this const Market& self) noexcept -> const std::string&
  {
    return self.name_;
  }

  void name(this Market& self, std::string new_name) noexcept
  {
    self.name_ = std::move(new_name);
  }

  auto min_order_quantity(this const Market& self) noexcept -> double
  {
    return self.min_order_quantity_;
  }

  void min_order_quantity(this Market& self, double new_min_order_qty) noexcept
  {
    self.min_order_quantity_ = new_min_order_qty;
  }

  auto quantity_step(this const Market& self) noexcept -> double
  {
    return self.quantity_step_;
  }

  void quantity_step(this Market& self, double new_qty_step) noexcept
  {
    self.quantity_step_ = new_qty_step;
  }

  auto base_tick_size(this const Market& self) noexcept -> double
  {
    return self.base_tick_size_;
  }

  void base_tick_size(this Market& self, double size) noexcept
  {
    self.base_tick_size_ = size;
  }

  auto price_tick_bands(this const Market& self) noexcept
   -> const std::vector<PriceTickBand>&
  {
    return self.price_tick_bands_;
  }

  void price_tick_bands(this Market& self, std::vector<PriceTickBand> bands)
  {
    auto ordered_bands = bands;
    auto valid = std::ranges::all_of(bands, [](const PriceTickBand& band) {
      return std::isfinite(band.threshold) && valid_tick_size(band.tick_size);
    });
    if(valid) {
      std::ranges::sort(ordered_bands, {}, &PriceTickBand::threshold);
      valid =
       std::ranges::adjacent_find(
        ordered_bands, {}, &PriceTickBand::threshold) == ordered_bands.end();
    }
    self.price_tick_bands_ = std::move(bands);
    self.ordered_tick_bands_ = std::move(ordered_bands);
    self.tick_bands_valid_ = valid;
  }

  auto tick_rules_valid(this const Market& self) noexcept -> bool
  {
    return valid_tick_size(self.base_tick_size_) && self.tick_bands_valid_;
  }

  auto round_price_down_to_tick(this const Market& self, double price) noexcept
   -> double
  {
    return self.walk_tick_grid(price, false, 0.0);
  }

  auto round_price_up_to_tick(this const Market& self, double price) noexcept
   -> double
  {
    return self.walk_tick_grid(price, true, 0.0);
  }

  auto round_price_to_nearest_tick(this const Market& self,
                                   double price) noexcept -> double
  {
    const auto lower = self.round_price_down_to_tick(price);
    const auto upper = self.round_price_up_to_tick(price);
    if(std::isnan(lower))
      return upper;
    if(std::isnan(upper) || lower == upper)
      return lower;
    const auto midpoint = std::midpoint(lower, upper);
    return price < std::nextafter(midpoint, lower) ? lower : upper;
  }

  auto move_price_by_ticks(this const Market& self,
                           double price,
                           double ticks) noexcept -> double
  {
    if(!std::isfinite(ticks) || std::trunc(ticks) != ticks)
      return missing_price;
    if(ticks == 0.0)
      return self.tick_rules_valid() && std::isfinite(price) ? price
                                                             : missing_price;
    return self.walk_tick_grid(price, ticks > 0.0, std::abs(ticks));
  }

  auto equivalent_rules(this const Market& self, const Market& other) noexcept
   -> bool
  {
    return self.min_order_quantity_ == other.min_order_quantity_ &&
           self.quantity_step_ == other.quantity_step_ &&
           self.base_tick_size_ == other.base_tick_size_ &&
           self.ordered_tick_bands_ == other.ordered_tick_bands_;
  }

private:
  static constexpr auto missing_price =
   std::numeric_limits<double>::quiet_NaN();
  static constexpr auto infinite_price =
   std::numeric_limits<double>::infinity();

  struct TickInterval {
    double lower;
    double upper;
    double tick_size;
  };

  static auto valid_tick_size(double size) noexcept -> bool
  {
    return std::isfinite(size) && size >= 0.0;
  }

  static auto tick_index(double price, double size) noexcept -> double
  {
    const auto index = price / size;
    const auto nearest = std::round(index);
    // Binary division can put a decimal grid point just beside its integer.
    if(nearest != 0.0 &&
       std::nextafter(std::nextafter(index, nearest), nearest) == nearest)
      return nearest;
    return index;
  }

  auto tick_interval(this const Market& self, std::size_t index) noexcept
   -> TickInterval
  {
    const auto& bands = self.ordered_tick_bands_;
    return {index == 0 ? -infinite_price : bands[index - 1].threshold,
            index == bands.size() ? infinite_price : bands[index].threshold,
            index == 0 ? self.base_tick_size_ : bands[index - 1].tick_size};
  }

  auto walk_tick_grid(this const Market& self,
                      double price,
                      bool upwards,
                      double count) noexcept -> double
  {
    if(!self.tick_rules_valid() || !std::isfinite(price))
      return missing_price;

    const auto& bands = self.ordered_tick_bands_;
    const auto start_band = static_cast<std::size_t>(
     std::ranges::upper_bound(bands, price, {}, &PriceTickBand::threshold) -
     bands.begin());
    const auto rounding = count == 0.0;
    auto remaining = rounding ? 1.0 : count;
    auto last_reached = price;

    for(auto band = start_band;; upwards ? ++band : --band) {
      const auto interval = self.tick_interval(band);
      const auto starting = band == start_band;
      if(interval.tick_size == 0.0)
        return starting || !rounding ? last_reached : missing_price;

      const auto lower_index = tick_index(interval.lower, interval.tick_size);
      const auto first = std::ceil(lower_index);
      const auto last =
       std::ceil(tick_index(interval.upper, interval.tick_size)) - 1.0;
      auto next = upwards ? first : last;
      if(starting) {
        const auto index = tick_index(price, interval.tick_size);
        if(rounding && std::trunc(index) == index && first <= index &&
           index <= last && std::isfinite(index))
          return price;
        if(!std::isfinite(index))
          return missing_price;
        next = upwards ? std::floor(index) + 1.0 : std::ceil(index) - 1.0;
      }

      if(first <= next && next <= last && std::isfinite(next)) {
        // Jump across the ticks in this interval before visiting the next band.
        const auto available = upwards ? last - next : next - first;
        const auto advance = std::min(remaining - 1.0, available);
        const auto target_index = upwards ? next + advance : next - advance;
        const auto target = target_index == lower_index
                             ? interval.lower
                             : target_index * interval.tick_size;
        if(!std::isfinite(target) || target < interval.lower ||
           target >= interval.upper ||
           (upwards ? target <= last_reached : target >= last_reached))
          return missing_price;
        if(remaining - 1.0 <= available)
          return target;
        last_reached = target;
        remaining -= available + 1.0;
      }

      if(upwards ? band == bands.size() : band == 0)
        return missing_price;
    }
  }

  std::string name_;

  double min_order_quantity_;
  double quantity_step_;
  double base_tick_size_{};
  std::vector<PriceTickBand> price_tick_bands_;
  std::vector<PriceTickBand> ordered_tick_bands_;
  bool tick_bands_valid_{true};
};

} // namespace pludux::backtest
