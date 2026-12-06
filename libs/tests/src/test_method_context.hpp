#pragma once

#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

import pludux;

struct StatelessMethodContext
{
  auto get_series_results(this const StatelessMethodContext&, const auto&)
   -> std::vector<double>&
  {
    static thread_local auto results = std::vector<double>{};
    return results;
  }
};

class NamedSeriesTestContext
{
public:
  using Method = pludux::ErasedSeriesMethod<NamedSeriesTestContext>;
  using Registry = pludux::OrderedNamedRegistry<Method>;

  NamedSeriesTestContext(const Registry& methods,
                         pludux::SeriesEvaluationResults& results,
                         std::size_t current_index)
      : methods_{methods}, results_{results}, current_index_{current_index}
  {}

  auto call_series_method(this const NamedSeriesTestContext& self,
                          const std::string& name,
                          pludux::AssetSnapshot asset) -> double
  {
    const auto method = self.methods_.get(name);
    if (!method) {
      return std::numeric_limits<double>::quiet_NaN();
    }
    return pludux::evaluate_series_method(method.value(), asset, self);
  }

  auto call_series_method(this const NamedSeriesTestContext& self,
                          const std::string& name,
                          pludux::AssetSnapshot asset,
                          pludux::MethodOutput output) -> double
  {
    const auto method = self.methods_.get(name);
    if (!method) {
      return std::numeric_limits<double>::quiet_NaN();
    }
    return pludux::evaluate_series_method(output, method.value(), asset, self);
  }

  auto get_series_result(this const NamedSeriesTestContext& self,
                         const std::string& name,
                         std::size_t index) -> double
  {
    const auto values = self.results_.results(name);
    if(!values || index >= values->get().size()) {
      return std::numeric_limits<double>::quiet_NaN();
    }
    return values->get()[index];
  }

  auto get_series_results(this NamedSeriesTestContext& self,
                          const auto& method_key) -> std::vector<double>&
  {
    if(!self.results_.results(method_key)) {
      self.results_.results(method_key, {});
    }
    return self.results_.results(method_key).value();
  }

  auto index(this const NamedSeriesTestContext& self) -> std::size_t
  {
    return self.current_index_;
  }

private:
  const Registry& methods_;
  pludux::SeriesEvaluationResults& results_;
  std::size_t current_index_;
};
