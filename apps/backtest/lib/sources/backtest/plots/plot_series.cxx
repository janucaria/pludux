module;

#include <cstddef>
#include <limits>
#include <span>
#include <variant>

export module pludux.backtest:plots.plot_series;

export namespace pludux::backtest {

class PlotSeries {
public:
  PlotSeries() = default;

  explicit PlotSeries(std::span<const double> samples) noexcept
  : data_{samples}
  {
  }

  explicit PlotSeries(double constant) noexcept
  : data_{constant}
  {
  }

  auto value_at(this const PlotSeries& self, std::size_t index) noexcept
   -> double
  {
    if(const auto* samples =
        std::get_if<std::span<const double>>(&self.data_)) {
      return index < samples->size() ? (*samples)[index]
                                      : std::numeric_limits<double>::quiet_NaN();
    }
    return std::get<double>(self.data_);
  }

private:
  std::variant<std::span<const double>, double> data_;
};

} // namespace pludux::backtest
