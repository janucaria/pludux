#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

import pludux.backtest;

namespace {

class ConcretePlotContext {
public:
  explicit ConcretePlotContext(
   std::shared_ptr<std::vector<double>> rendered_values)
  : rendered_values_{std::move(rendered_values)}
  {
  }

  void render_plot_line(const pludux::backtest::PlotSeries& data, std::uint32_t) const
  {
    capture(data);
  }

  void render_plot_histogram(const pludux::backtest::PlotSeries& data,
                             std::uint32_t) const
  {
    capture(data);
  }

  void render_plot_momentum_histogram(const pludux::backtest::PlotSeries& data,
                                      const std::vector<std::uint32_t>&) const
  {
    capture(data);
  }

  auto series_results(const std::string&) const -> pludux::backtest::PlotSeries
  {
    return pludux::backtest::PlotSeries{samples_};
  }

  auto results_size() const -> std::size_t
  {
    return 3;
  }

private:
  void capture(const pludux::backtest::PlotSeries& data) const
  {
    const auto size = results_size();
    rendered_values_->resize(size);
    for(auto index = std::size_t{}; index < size; ++index) {
      (*rendered_values_)[index] = data.value_at(index);
    }
  }

  std::shared_ptr<std::vector<double>> rendered_values_;
  std::vector<double> samples_{2.0, 4.0};
};

} // namespace

TEST(ErasedPlotMethodTest, UsesConcreteContextType)
{
  using namespace pludux::backtest;

  auto rendered_values = std::make_shared<std::vector<double>>();
  const auto method =
   ErasedPlotMethod<ConcretePlotContext>{HLinePlotMethod{42.0}};

  method(ConcretePlotContext{rendered_values});

  EXPECT_EQ(*rendered_values, (std::vector<double>{42.0, 42.0, 42.0}));
}

TEST(ErasedPlotSourceMethodTest, UsesConcreteContextType)
{
  using namespace pludux::backtest;

  auto rendered_values = std::make_shared<std::vector<double>>();
  const auto source =
   ErasedPlotSourceMethod<ConcretePlotContext>{ConstantPlotSourceMethod{7.0}};

  const auto context = ConcretePlotContext{rendered_values};
  context.render_plot_line(source(context), 0);
  EXPECT_EQ(*rendered_values, (std::vector<double>{7.0, 7.0, 7.0}));
}

TEST(ErasedPlotSourceMethodTest, BorrowsSamplesForTheChartBarCount)
{
  using namespace pludux::backtest;

  auto rendered_values = std::make_shared<std::vector<double>>();
  const auto source =
   ErasedPlotSourceMethod<ConcretePlotContext>{SeriesPlotSourceMethod{"values"}};

  const auto context = ConcretePlotContext{rendered_values};
  context.render_plot_line(source(context), 0);

  ASSERT_EQ(rendered_values->size(), 3U);
  EXPECT_DOUBLE_EQ(rendered_values->at(0), 2.0);
  EXPECT_DOUBLE_EQ(rendered_values->at(1), 4.0);
  EXPECT_TRUE(std::isnan(rendered_values->at(2)));
}
