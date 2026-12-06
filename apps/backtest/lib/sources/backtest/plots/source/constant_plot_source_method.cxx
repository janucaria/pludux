export module pludux.backtest:plots.constant_plot_source_method;

import :plots.plot_series;
import :plots.plot_method_contextable;

export namespace pludux::backtest {

class ConstantPlotSourceMethod {
public:
  ConstantPlotSourceMethod(double value = 0.0)
  : value_{value}
  {
  }

  auto operator==(this const ConstantPlotSourceMethod& self,
                  const ConstantPlotSourceMethod& other) noexcept -> bool
  {
    return self.value() == other.value();
  }

  auto operator()(this const ConstantPlotSourceMethod& self,
                  const PlotMethodContextable auto&)
   -> PlotSeries
  {
    return PlotSeries{self.value_};
  }

  auto value(this const ConstantPlotSourceMethod& self) noexcept -> double
  {
    return self.value_;
  }

  void value(this ConstantPlotSourceMethod& self, double value) noexcept
  {
    self.value_ = value;
  }

private:
  double value_;
};

} // namespace pludux::backtest
