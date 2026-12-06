module;

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

export module pludux.backtest:plots.plot_method_contextable;

import :plots.plot_series;

export namespace pludux::backtest {

template<typename TContext>
concept PlotMethodContextable = requires(const TContext& context,
                                         const PlotSeries& data,
                                         std::string series_name,
                                         std::uint32_t color,
                                         std::vector<std::uint32_t> colors) {
  context.render_plot_line(data, color);

  context.render_plot_histogram(data, color);

  context.render_plot_momentum_histogram(data, colors);

  { context.series_results(series_name) } -> std::same_as<PlotSeries>;

  { context.results_size() } -> std::convertible_to<std::size_t>;
};

} // namespace pludux::backtest
