module;

#include <string>
#include <utility>

export module pludux.backtest:plots.series_plot_source_method;

import :plots.plot_series;
import :plots.plot_method_contextable;

export namespace pludux::backtest {

class SeriesPlotSourceMethod {
public:
  SeriesPlotSourceMethod(std::string series_name = "")
  : series_name_{std::move(series_name)}
  {
  }

  auto operator==(const SeriesPlotSourceMethod&) const noexcept
   -> bool = default;

  auto operator()(this const SeriesPlotSourceMethod& self,
                  const PlotMethodContextable auto& context)
   -> PlotSeries
  {
    return context.series_results(self.series_name_);
  }

  auto series_name(this const SeriesPlotSourceMethod& self) noexcept
   -> const std::string&
  {
    return self.series_name_;
  }

  void series_name(this SeriesPlotSourceMethod& self,
                   std::string series_name) noexcept
  {
    self.series_name_ = std::move(series_name);
  }

private:
  std::string series_name_;
};

} // namespace pludux::backtest
