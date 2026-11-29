module;

#include <map>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <jsoncons/json.hpp>
#include <jsoncons/reflect/json_traits.hpp>

export module pludux.apps.backtest.serialization;

import pludux.backtest;
import pludux.apps.backtest.portfolio_strategy_selections;

import pludux.apps.backtest.document_state;
import pludux.apps.backtest.view_state;
import pludux.apps.backtest.application_state;

namespace {

static_assert(std::numeric_limits<double>::is_iec559 &&
              std::numeric_limits<double>::digits == 53 &&
              std::numeric_limits<double>::max_exponent == 1024);

template<typename T>
auto conversion_failed() -> jsoncons::conversion_result<T>
{
  return jsoncons::conversion_result<T>{jsoncons::unexpect,
                                        jsoncons::conv_errc::conversion_failed};
}

template<typename T, typename Json>
auto strict_as(const Json& json) -> T
{
  if constexpr(std::is_same_v<T, bool>) {
    if(!json.is_bool()) {
      throw std::invalid_argument{"Expected a JSON boolean"};
    }
    return json.template as<bool>();
  } else if constexpr(std::is_same_v<T, std::string>) {
    if(!json.is_string()) {
      throw std::invalid_argument{"Expected a JSON string"};
    }
    return json.template as<std::string>();
  } else if constexpr(std::is_floating_point_v<T>) {
    if(!json.is_number()) {
      throw std::invalid_argument{"Expected a JSON number"};
    }
    const auto value = json.template as<T>();
    if(!std::isfinite(value)) {
      throw std::invalid_argument{"Expected a finite JSON number"};
    }
    return value;
  } else if constexpr(std::is_integral_v<T> && !std::is_same_v<T, bool>) {
    if(!json.is_number()) {
      throw std::invalid_argument{"Expected a JSON number"};
    }

    if(json.is_uint64()) {
      const auto value = json.template as<std::uint64_t>();
      if constexpr(std::is_signed_v<T>) {
        if(value > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
          throw std::out_of_range{"JSON integer is out of range"};
        }
      } else if(value > std::numeric_limits<T>::max()) {
        throw std::out_of_range{"JSON integer is out of range"};
      }
      return static_cast<T>(value);
    }

    if(json.is_int64()) {
      const auto value = json.template as<std::int64_t>();
      if constexpr(std::is_unsigned_v<T>) {
        if(value < 0 || static_cast<std::uint64_t>(value) >
                         std::numeric_limits<T>::max()) {
          throw std::out_of_range{"JSON integer is out of range"};
        }
      } else if(value < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
                value > static_cast<std::int64_t>(std::numeric_limits<T>::max())) {
        throw std::out_of_range{"JSON integer is out of range"};
      }
      return static_cast<T>(value);
    }

    const auto value = json.template as<double>();
    if(!std::isfinite(value) || std::trunc(value) != value) {
      throw std::invalid_argument{"Expected an integral JSON number"};
    }
    constexpr auto max_exact_integer = 9'007'199'254'740'991.0;
    if(std::abs(value) > max_exact_integer) {
      throw std::out_of_range{"Floating JSON integer is not lossless"};
    }
    if constexpr(std::is_unsigned_v<T>) {
      if(value < 0.0 ||
         value > static_cast<double>(std::numeric_limits<T>::max())) {
        throw std::out_of_range{"JSON integer is out of range"};
      }
    } else if(value < static_cast<double>(std::numeric_limits<T>::min()) ||
              value > static_cast<double>(std::numeric_limits<T>::max())) {
      throw std::out_of_range{"JSON integer is out of range"};
    }
    return static_cast<T>(value);
  } else {
    return json.template as<T>();
  }
}

template<typename T, typename Json>
auto required_as(const Json& json, const std::string& key) -> T
{
  return strict_as<T>(json.at(key));
}

template<typename T, typename Json>
auto value_or(const Json& json, const std::string& key, const T& default_value)
 -> T
{
  return json.contains(key) ? strict_as<T>(json.at(key)) : default_value;
}

template<typename THandle, typename Json>
auto optional_handle_or(const Json& json,
                        const std::string& key,
                        const THandle& default_value) -> THandle
{
  if(!json.contains(key)) {
    return default_value;
  }
  const auto& value = json.at(key);
  return value.is_null() ? THandle{} : strict_as<THandle>(value);
}

auto checked_store_index(pludux::backtest::StoreIndex index)
 -> pludux::backtest::StoreIndex
{
  if(index == std::numeric_limits<pludux::backtest::StoreIndex>::max()) {
    throw std::out_of_range{"Workspace resource index is out of range"};
  }
  return index;
}

template<typename Json>
auto store_indices_from_json(const Json& json)
 -> std::vector<pludux::backtest::StoreIndex>
{
  if(!json.is_array()) {
    throw std::invalid_argument{"Expected a JSON array of workspace indices"};
  }
  auto indices = std::vector<pludux::backtest::StoreIndex>{};
  indices.reserve(json.size());
  for(const auto& value : json.array_range()) {
    indices.push_back(
     checked_store_index(strict_as<pludux::backtest::StoreIndex>(value)));
  }
  return indices;
}

template<typename Json>
auto store_indices_to_json(
 const std::vector<pludux::backtest::StoreIndex>& indices) -> Json
{
  auto json = typename Json::array();
  for(const auto index : indices) {
    json.push_back(checked_store_index(index));
  }
  return json;
}

template<typename Json>
auto object_or_empty(const Json& json, const std::string& key) -> Json
{
  if(!json.contains(key)) {
    return Json{};
  }
  auto value = json.at(key);
  if(!value.is_object()) {
    throw std::invalid_argument{"Expected a JSON object"};
  }
  return value;
}

template<typename Json, typename TValue>
void set_json(Json& json,
              const auto& aset,
              const std::string& key,
              const TValue& value)
{
  json[key] =
   jsoncons::reflect::json_traits<Json, TValue>::to_json(aset, value);
}

template<typename Json, typename THandle>
void set_optional_handle(Json& json,
                         const auto& aset,
                         const std::string& key,
                         const THandle& handle)
{
  if(handle.valid()) {
    set_json(json, aset, key, handle);
  } else {
    json[key] = Json::null();
  }
}

template<typename Json, typename TValue>
auto vector_to_json(const auto& aset, const std::vector<TValue>& values) -> Json
{
  auto json = typename Json::array();
  for(const auto& value : values) {
    json.push_back(
     jsoncons::reflect::json_traits<Json, TValue>::to_json(aset, value));
  }
  return json;
}

template<typename TValue, typename Json>
auto vector_from_json(const Json& json) -> std::vector<TValue>
{
  auto values = std::vector<TValue>{};
  values.reserve(json.size());
  for(const auto& item : json.array_range()) {
    values.push_back(item.template as<TValue>());
  }
  return values;
}

template<typename Json>
auto strategy_entry_to_json(const auto& aset, const pludux::backtest::Strategy& strategy)
 -> Json
{
  auto json = Json{};
  json["name"] = strategy.name();
  json["config"] =
   jsoncons::reflect::json_traits<Json, pludux::backtest::Strategy>::to_json(
    aset, strategy);
  return json;
}

template<typename Json>
void migrate_workspace_call_nodes(Json& config)
{
  if(config.is_array()) {
    for(auto& item : config.array_range()) {
      migrate_workspace_call_nodes(item);
    }
  } else if(config.is_object()) {
    for(auto& member : config.object_range()) {
      auto& value = member.value();
      if(member.key() == "method" && value.is_string() &&
         value.as_string_view() == "OTHER.CALL") {
        value = "CALL.FIELD";
      } else {
        migrate_workspace_call_nodes(value);
      }
    }
  }
}

template<typename Json>
auto strategy_entry_from_json(const Json& json) -> pludux::backtest::Strategy
{
  using Strategy = pludux::backtest::Strategy;
  auto strategy = Strategy{};
  if(json.contains("config")) {
    auto config = json.at("config");
    // Keep the old expression editable with an unset tag after the workspace
    // opens.
    migrate_workspace_call_nodes(config);
    strategy = strict_as<Strategy>(config);
  }
  strategy.name(value_or<std::string>(json, "name", Strategy{}.name()));
  return strategy;
}

template<typename Json>
auto strategies_to_json(const auto& aset,
                    const std::vector<pludux::backtest::Strategy>& values) -> Json
{
  auto json = typename Json::array();
  for(const auto& value : values) {
    json.push_back(strategy_entry_to_json<Json>(aset, value));
  }
  return json;
}

template<typename Json>
auto strategies_from_json(const Json& json) -> std::vector<pludux::backtest::Strategy>
{
  auto values = std::vector<pludux::backtest::Strategy>{};
  values.reserve(json.size());
  for(const auto& item : json.array_range()) {
    values.push_back(strategy_entry_from_json(item));
  }
  return values;
}

template<typename Json>
auto strategy_performance_from_json(const Json& json)
 -> pludux::backtest::StrategyPerformanceConfig
{
  using namespace pludux::backtest;
  const auto defaults = StrategyPerformanceConfig{};
  const auto serialize_break_even = [](auto value) -> std::string {
    if(value == StrategyPerformanceBreakEvenTreatment::Skip) {
      return "SKIP";
    }
    if(value == StrategyPerformanceBreakEvenTreatment::CountAsWin) {
      return "COUNT_AS_WIN";
    }
    return "COUNT_AS_LOSS";
  };
  const auto break_even_value = value_or<std::string>(
   json,
   "breakEvenTreatment",
   serialize_break_even(defaults.break_even_treatment()));
  const auto break_even_treatment = [&] {
    if(break_even_value == "SKIP") {
      return StrategyPerformanceBreakEvenTreatment::Skip;
    }
    if(break_even_value == "COUNT_AS_WIN") {
      return StrategyPerformanceBreakEvenTreatment::CountAsWin;
    }
    if(break_even_value == "COUNT_AS_LOSS") {
      return StrategyPerformanceBreakEvenTreatment::CountAsLoss;
    }
    throw std::invalid_argument{"Invalid break-even treatment"};
  }();
  const auto history = object_or_empty(json, "history");
  const auto mode_value = value_or<std::int32_t>(
   history, "mode", static_cast<std::int32_t>(defaults.history().mode()));
  if(mode_value <
      static_cast<std::int32_t>(StrategyPerformanceHistoryMode::All) ||
     mode_value > static_cast<std::int32_t>(
                   StrategyPerformanceHistoryMode::ExponentialDecay)) {
    throw std::invalid_argument{"Invalid strategy-performance history mode"};
  }
  const auto bayesian = object_or_empty(json, "bayesian");
  const auto default_win = BetaBernoulliModelNode{};
  auto default_win_json = Json{};
  default_win_json["method"] = "DISTRIBUTION.BETA_BERNOULLI";
  const auto win = bayesian.contains("winProbability")
                    ? bayesian.at("winProbability")
                    : std::move(default_win_json);
  if(required_as<std::string>(win, "method") != "DISTRIBUTION.BETA_BERNOULLI") {
    throw std::invalid_argument{"Unsupported Bayesian win model"};
  }
  const auto win_params = object_or_empty(win, "params");
  const auto parse_payoff = [](const auto& payoff) {
    if(required_as<std::string>(payoff, "method") !=
       "DISTRIBUTION.GAMMA_INVERSE_GAMMA") {
      throw std::invalid_argument{"Unsupported Bayesian payoff model"};
    }
    const auto params = object_or_empty(payoff, "params");
    const auto defaults = GammaPayoffModelNode{};
    return BayesianPayoffModelNode{GammaPayoffModelNode{
     value_or<double>(params,
                      "priorMeanMagnitude",
                      defaults.prior_mean_magnitude()),
     value_or<double>(params, "priorStrength", defaults.prior_strength()),
     value_or<double>(params,
                      "coefficientOfVariation",
                      defaults.coefficient_of_variation())}};
  };
  const auto default_payoff = [] {
    auto payoff = Json{};
    payoff["method"] = "DISTRIBUTION.GAMMA_INVERSE_GAMMA";
    return payoff;
  };
  return StrategyPerformanceConfig{
   StrategyPerformanceHistoryPolicy{
    static_cast<StrategyPerformanceHistoryMode>(mode_value),
    value_or<std::uint32_t>(
     history, "rollingWindow", defaults.history().rolling_window()),
    value_or<double>(
     history, "exponentialDecay", defaults.history().exponential_decay())},
   StrategyPerformanceBayesianConfig{
    BayesianWinModelNode{BetaBernoulliModelNode{
     value_or<double>(
      win_params, "priorWinProbability", default_win.prior_probability()),
     value_or<double>(
      win_params, "priorStrength", default_win.prior_strength())}},
    parse_payoff(bayesian.contains("winningPayoff")
                  ? bayesian.at("winningPayoff")
                  : default_payoff()),
    parse_payoff(bayesian.contains("losingPayoff") ? bayesian.at("losingPayoff")
                                                   : default_payoff())},
   break_even_treatment};
}

template<typename Json>
auto strategy_performance_to_json(
 const pludux::backtest::StrategyPerformanceConfig& config) -> Json
{
  auto json = Json{};
  switch(config.break_even_treatment()) {
  case pludux::backtest::StrategyPerformanceBreakEvenTreatment::Skip:
    json["breakEvenTreatment"] = "SKIP";
    break;
  case pludux::backtest::StrategyPerformanceBreakEvenTreatment::CountAsWin:
    json["breakEvenTreatment"] = "COUNT_AS_WIN";
    break;
  case pludux::backtest::StrategyPerformanceBreakEvenTreatment::CountAsLoss:
    json["breakEvenTreatment"] = "COUNT_AS_LOSS";
    break;
  }
  json["history"]["mode"] = static_cast<std::int32_t>(config.history().mode());
  json["history"]["rollingWindow"] = config.history().rolling_window();
  json["history"]["exponentialDecay"] = config.history().exponential_decay();
  const auto* win_model =
   bayesian_model_node_cast<pludux::backtest::BetaBernoulliModelNode>(
    config.bayesian().win_probability_model());
  if(win_model == nullptr) {
    throw std::invalid_argument{"Unsupported Bayesian win model"};
  }
  json["bayesian"]["winProbability"]["method"] = "DISTRIBUTION.BETA_BERNOULLI";
  json["bayesian"]["winProbability"]["params"]["priorWinProbability"] =
   win_model->prior_probability();
  json["bayesian"]["winProbability"]["params"]["priorStrength"] =
   win_model->prior_strength();

  const auto serialize_payoff = [&json](const char* name,
                                        const auto& model_node) {
    const auto* model =
     bayesian_model_node_cast<pludux::backtest::GammaPayoffModelNode>(
      model_node);
    if(model == nullptr) {
      throw std::invalid_argument{"Unsupported Bayesian payoff model"};
    }
    json["bayesian"][name]["method"] = "DISTRIBUTION.GAMMA_INVERSE_GAMMA";
    json["bayesian"][name]["params"]["priorMeanMagnitude"] =
     model->prior_mean_magnitude();
    json["bayesian"][name]["params"]["priorStrength"] = model->prior_strength();
    json["bayesian"][name]["params"]["coefficientOfVariation"] =
     model->coefficient_of_variation();
  };
  serialize_payoff("winningPayoff", config.bayesian().winning_payoff_model());
  serialize_payoff("losingPayoff", config.bayesian().losing_payoff_model());
  return json;
}

} // namespace

export namespace jsoncons::reflect {

template<typename Json>
struct json_traits<Json, pludux::NumericInputNode> {
  using value_type = pludux::NumericInputNode;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      const auto representation = value_or<std::int32_t>(
       json,
       "representation",
       static_cast<std::int32_t>(defaults.representation()));
      if(representation <
          static_cast<std::int32_t>(value_type::ValueRepresentation::Decimal) ||
         representation > static_cast<std::int32_t>(
                           value_type::ValueRepresentation::UnsignedInteger)) {
        throw std::invalid_argument{"Invalid numeric input representation"};
      }
      return result_type{value_type{
       value_or<std::string>(json, "label", defaults.label()),
       static_cast<value_type::ValueRepresentation>(representation),
       value_or<double>(json, "value", defaults.value())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& input)
  {
    auto json = Json{};
    json["label"] = input.label();
    json["representation"] = static_cast<std::int32_t>(input.representation());
    json["value"] = input.value();
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::PositionSizingNode> {
  using value_type = pludux::backtest::PositionSizingNode;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      using namespace pludux::backtest;
      const auto method = required_as<std::string>(json, "method");
      const auto params = object_or_empty(json, "params");
      if(method == "POSITION_SIZING.RISK_DISTANCE") {
        const auto defaults = RiskDistancePositionSizing{};
        return result_type{value_type{RiskDistancePositionSizing{
         value_or<double>(params, "riskFraction", defaults.risk_fraction())}}};
      }
      if(method == "POSITION_SIZING.FIXED_QUANTITY") {
        const auto defaults = FixedQuantityPositionSizing{};
        return result_type{value_type{
         FixedQuantityPositionSizing{
          value_or<double>(params, "quantity", defaults.quantity())}}};
      }
      if(method == "POSITION_SIZING.FIXED_BUDGET") {
        const auto defaults = FixedBudgetPositionSizing{};
        return result_type{value_type{
         FixedBudgetPositionSizing{
          value_or<double>(params, "budget", defaults.budget())}}};
      }
      if(method == "POSITION_SIZING.EQUITY_FRACTION") {
        const auto defaults = EquityFractionPositionSizing{};
        return result_type{value_type{EquityFractionPositionSizing{
         value_or<double>(params,
                          "equityFraction",
                          defaults.equity_fraction())}}};
      }
      if(method == "POSITION_SIZING.STRATEGY_PERFORMANCE_BAYESIAN_KELLY") {
        const auto defaults = StrategyPerformanceBayesianKellySizing{};
        const auto estimate_name = value_or<std::string>(
         params,
         "estimate",
         defaults.estimate() ==
             StrategyPerformanceBayesianKellyEstimate::PosteriorMean
          ? "POSTERIOR_MEAN"
          : "ADVERSE_QUANTILES");
        const auto estimate =
         estimate_name == "POSTERIOR_MEAN"
          ? StrategyPerformanceBayesianKellyEstimate::PosteriorMean
         : estimate_name == "ADVERSE_QUANTILES"
           ? StrategyPerformanceBayesianKellyEstimate::AdverseQuantiles
           : throw std::invalid_argument{"Invalid Bayesian Kelly estimate"};
        return result_type{value_type{StrategyPerformanceBayesianKellySizing{
         estimate,
         value_or<double>(params,
                          "centralCredibleMass",
                          defaults.central_credible_mass()),
         value_or<double>(params,
                          "kellyMultiplier",
                          defaults.kelly_multiplier()),
         value_or<double>(params,
                          "maxEquityFraction",
                          defaults.maximum_equity_fraction())}}};
      }
      throw std::invalid_argument{"Unsupported position sizing method"};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& node)
  {
    using namespace pludux::backtest;
    auto json = Json{};
    if(const auto* value =
        position_sizing_node_cast<RiskDistancePositionSizing>(node)) {
      json["method"] = "POSITION_SIZING.RISK_DISTANCE";
      json["params"]["riskFraction"] = value->risk_fraction();
    } else if(const auto* value =
               position_sizing_node_cast<FixedQuantityPositionSizing>(node)) {
      json["method"] = "POSITION_SIZING.FIXED_QUANTITY";
      json["params"]["quantity"] = value->quantity();
    } else if(const auto* value =
               position_sizing_node_cast<FixedBudgetPositionSizing>(node)) {
      json["method"] = "POSITION_SIZING.FIXED_BUDGET";
      json["params"]["budget"] = value->budget();
    } else if(const auto* value =
               position_sizing_node_cast<EquityFractionPositionSizing>(node)) {
      json["method"] = "POSITION_SIZING.EQUITY_FRACTION";
      json["params"]["equityFraction"] = value->equity_fraction();
    } else if(const auto* value =
               position_sizing_node_cast<StrategyPerformanceBayesianKellySizing>(
                node)) {
      json["method"] = "POSITION_SIZING.STRATEGY_PERFORMANCE_BAYESIAN_KELLY";
      json["params"]["estimate"] =
       value->estimate() == StrategyPerformanceBayesianKellyEstimate::PosteriorMean
        ? "POSTERIOR_MEAN"
        : "ADVERSE_QUANTILES";
      json["params"]["centralCredibleMass"] = value->central_credible_mass();
      json["params"]["kellyMultiplier"] = value->kelly_multiplier();
      json["params"]["maxEquityFraction"] = value->maximum_equity_fraction();
    } else {
      throw std::invalid_argument{"Unsupported position sizing method"};
    }
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::DrawdownAdjustment> {
  using value_type = pludux::backtest::DrawdownAdjustment;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<bool>(json, "enabled", defaults.enabled()),
       value_or<double>(json, "drawdownStep", defaults.drawdown_step()),
       value_or<double>(json, "sizeReduction", defaults.size_reduction()),
       value_or<double>(json,
                        "notionalEquityReduction",
                        defaults.notional_equity_reduction())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& adjustment)
  {
    auto json = Json{};
    json["enabled"] = adjustment.enabled();
    json["drawdownStep"] = adjustment.drawdown_step();
    json["sizeReduction"] = adjustment.size_reduction();
    json["notionalEquityReduction"] = adjustment.notional_equity_reduction();
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::InsufficientCashPolicy> {
  using value_type = pludux::backtest::InsufficientCashPolicy;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_string();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto value = json.template as<std::string>();
      if(value == "Reject") {
        return result_type{value_type::Reject};
      }
      if(value == "CapToAvailableCash") {
        return result_type{value_type::CapToAvailableCash};
      }
      return conversion_failed<value_type>();
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& policy)
  {
    switch(policy) {
    case value_type::Reject:
      return Json{"Reject"};
    case value_type::CapToAvailableCash:
      return Json{"CapToAvailableCash"};
    }

    return Json{"Reject"};
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Profile> {
  using value_type = pludux::backtest::Profile;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<std::string>(json, "name", defaults.name()),
       value_or<pludux::backtest::PositionSizingNode>(
        json, "positionSizing", defaults.position_sizing()),
       value_or<pludux::backtest::DrawdownAdjustment>(
        json, "drawdownAdjustment", defaults.drawdown_adjustment()),
       value_or<pludux::backtest::InsufficientCashPolicy>(
        json, "insufficientCashPolicy", defaults.insufficient_cash_policy())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& profile)
  {
    auto json = Json{};
    json["name"] = profile.name();
    set_json(json, aset, "positionSizing", profile.position_sizing());
    set_json(json, aset, "drawdownAdjustment", profile.drawdown_adjustment());
    set_json(
     json, aset, "insufficientCashPolicy", profile.insufficient_cash_policy());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::BrokerFee> {
  using value_type = pludux::backtest::BrokerFee;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      const auto fee_type = value_or<std::uint32_t>(
       json, "feeType", static_cast<std::uint32_t>(defaults.fee_type()));
      const auto fee_position = value_or<std::uint32_t>(
       json,
       "feePosition",
       static_cast<std::uint32_t>(defaults.fee_position()));
      const auto fee_trigger = value_or<std::uint32_t>(
       json, "feeTrigger", static_cast<std::uint32_t>(defaults.fee_trigger()));
      if(fee_type > static_cast<std::uint32_t>(value_type::FeeType::Fixed) ||
         fee_position >
          static_cast<std::uint32_t>(value_type::FeePosition::LongAndShort) ||
         fee_trigger >
          static_cast<std::uint32_t>(value_type::FeeTrigger::All)) {
        throw std::invalid_argument{"Invalid broker fee enum value"};
      }
      return result_type{value_type{
       value_or<std::string>(json, "name", defaults.name()),
       static_cast<value_type::FeeType>(fee_type),
       static_cast<value_type::FeePosition>(fee_position),
       static_cast<value_type::FeeTrigger>(fee_trigger),
       value_or<double>(json, "feeValue", defaults.value())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& fee)
  {
    auto json = Json{};
    json["name"] = fee.name();
    json["feeType"] = static_cast<std::uint32_t>(fee.fee_type());
    json["feePosition"] = static_cast<std::uint32_t>(fee.fee_position());
    json["feeTrigger"] = static_cast<std::uint32_t>(fee.fee_trigger());
    json["feeValue"] = fee.value();
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Broker> {
  using value_type = pludux::backtest::Broker;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<std::string>(json, "name", defaults.name()),
       json.contains("fees")
        ? vector_from_json<pludux::backtest::BrokerFee>(json.at("fees"))
        : defaults.fees()}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& broker)
  {
    auto json = Json{};
    json["name"] = broker.name();
    json["fees"] = vector_to_json<Json>(aset, broker.fees());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Market> {
  using value_type = pludux::backtest::Market;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<std::string>(json, "name", defaults.name()),
       value_or<double>(json,
                        "minOrderQuantity",
                        defaults.min_order_quantity()),
       value_or<double>(json, "quantityStep", defaults.quantity_step())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& market)
  {
    auto json = Json{};
    json["name"] = market.name();
    json["minOrderQuantity"] = market.min_order_quantity();
    json["quantityStep"] = market.quantity_step();
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::AssetQuoteFieldResolver> {
  using value_type = pludux::AssetQuoteFieldResolver;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<std::string>(json, "datetimeField", defaults.datetime_field()),
       value_or<std::string>(json, "openField", defaults.open_field()),
       value_or<std::string>(json, "highField", defaults.high_field()),
       value_or<std::string>(json, "lowField", defaults.low_field()),
       value_or<std::string>(json, "closeField", defaults.close_field()),
       value_or<std::string>(json, "volumeField", defaults.volume_field())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& resolver)
  {
    auto json = Json{};
    json["datetimeField"] = resolver.datetime_field();
    json["openField"] = resolver.open_field();
    json["highField"] = resolver.high_field();
    json["lowField"] = resolver.low_field();
    json["closeField"] = resolver.close_field();
    json["volumeField"] = resolver.volume_field();
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::AssetData> {
  using value_type = pludux::AssetData;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      auto data = std::vector<double>{};
      if(json.contains("data")) {
        for(const auto& item : json.at("data").array_range()) {
          data.push_back(item.is_null()
                          ? std::numeric_limits<double>::quiet_NaN()
                          : strict_as<double>(item));
        }
      }

      auto asset_data = value_type{};
      asset_data.data(std::move(data));
      return result_type{std::move(asset_data)};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& asset_data)
  {
    auto json = Json{};
    json["data"] = asset_data.data();
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::AssetHistory> {
  using value_type = pludux::AssetHistory;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      auto history = value_type{};
      if(json.contains("fieldData")) {
        for(const auto& [field, data_json] :
            json.at("fieldData").object_range()) {
          history.insert(field, data_json.template as<pludux::AssetData>());
        }
      }
      return result_type{std::move(history)};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& history)
  {
    auto json = Json{};
    auto field_data_json = Json{};
    for(const auto& [field, data] : history.field_data()) {
      set_json(field_data_json, aset, field, data);
    }
    json["fieldData"] = std::move(field_data_json);
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Asset> {
  using value_type = pludux::backtest::Asset;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<std::string>(json, "name", defaults.name()),
       value_or<pludux::AssetHistory>(json, "history", defaults.history()),
       value_or<pludux::AssetQuoteFieldResolver>(
        json, "fieldResolver", defaults.field_resolver())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& asset)
  {
    auto json = Json{};
    json["name"] = asset.name();
    set_json(json, aset, "history", asset.history());
    set_json(json, aset, "fieldResolver", asset.field_resolver());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Watchlist> {
  using value_type = pludux::backtest::Watchlist;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;
  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      using namespace pludux::backtest;
      auto events = std::vector<WatchlistEvent>{};
      if(json.contains("events")) {
        for(const auto& event : json.at("events").array_range()) {
          const auto action = strict_as<std::string>(event.at("action"));
          if(action != "add" && action != "remove") {
            throw std::invalid_argument{"Invalid Watchlist event action"};
          }
          events.push_back({strict_as<double>(event.at("datetime")),
                            event.at("asset").template as<AssetStoreHandle>(),
                            action == "add" ? WatchlistEventAction::Add
                                            : WatchlistEventAction::Remove});
        }
      }
      return result_type{value_type{
       value_or<std::string>(json, "name", defaults.name()),
       json.contains("assets")
        ? vector_from_json<AssetStoreHandle>(json.at("assets"))
        : defaults.asset_handles(),
       std::move(events)}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& watchlist)
  {
    auto json = Json{};
    json["name"] = watchlist.name();
    json["assets"] = vector_to_json<Json>(aset, watchlist.asset_handles());
    if(!watchlist.events().empty()) {
      auto events = typename Json::array();
      for(const auto& event : watchlist.events()) {
        auto row = Json{};
        row["datetime"] = event.datetime;
        set_json(row, aset, "asset", event.asset_handle);
        row["action"] = event.action == pludux::backtest::WatchlistEventAction::Add
                         ? "add"
                         : "remove";
        events.push_back(std::move(row));
      }
      json["events"] = std::move(events);
    }
    return json;
  }
};

template<typename Json, typename THandle>
  requires std::same_as<THandle, pludux::backtest::AssetStoreHandle> ||
           std::same_as<THandle, pludux::backtest::WatchlistStoreHandle> ||
           std::same_as<THandle, pludux::backtest::StrategyStoreHandle> ||
           std::same_as<THandle, pludux::backtest::MarketStoreHandle> ||
           std::same_as<THandle, pludux::backtest::BrokerStoreHandle> ||
           std::same_as<THandle, pludux::backtest::ProfileStoreHandle> ||
           std::same_as<THandle, pludux::backtest::SystemStoreHandle> ||
           std::same_as<THandle, pludux::backtest::PortfolioStoreHandle> ||
           std::same_as<THandle, pludux::backtest::CallStoreHandle>
struct json_traits<Json, THandle> {
  using value_type = THandle;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       checked_store_index(
        required_as<pludux::backtest::StoreIndex>(json, "slotIndex")),
       required_as<pludux::backtest::StoreGeneration>(json, "generation")}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& handle)
  {
    if(!handle.valid()) {
      throw std::invalid_argument{"Expected a resource handle"};
    }
    auto json = Json{};
    json["slotIndex"] = handle.slot_index();
    json["generation"] = handle.generation();
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::StoreSlot> {
  using value_type = pludux::backtest::StoreSlot;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       checked_store_index(
        required_as<pludux::backtest::StoreIndex>(json, "valueIndex")),
       required_as<pludux::backtest::StoreGeneration>(json, "generation"),
       required_as<bool>(json, "alive")}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& slot)
  {
    auto json = Json{};
    json["valueIndex"] = checked_store_index(slot.value_index());
    json["generation"] = slot.generation();
    json["alive"] = slot.alive();
    return json;
  }
};

template<typename Json, typename TValue, typename THandle>
struct json_traits<Json,
                        pludux::backtest::StoreDataResolver<TValue, THandle>> {
  using value_type = pludux::backtest::StoreDataResolver<TValue, THandle>;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       vector_from_json<pludux::backtest::StoreSlot>(json.at("slots")),
       store_indices_from_json(json.at("valueToSlotIndices")),
       store_indices_from_json(json.at("freeSlotIndices"))}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& resolver)
  {
    auto json = Json{};
    json["slots"] = vector_to_json<Json>(aset, resolver.slots());
    json["valueToSlotIndices"] =
     store_indices_to_json<Json>(resolver.value_to_slot_indices());
    json["freeSlotIndices"] =
     store_indices_to_json<Json>(resolver.free_slot_indices());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::StrategySetup> {
  using value_type = pludux::backtest::StrategySetup;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      if(!json.is_object()) return conversion_failed<value_type>();
      const auto defaults = value_type{};
      return result_type{value_type{
       optional_handle_or<pludux::backtest::StrategyStoreHandle>(
        json, "strategy", defaults.strategy_handle()),
       json.contains("inputs")
        ? vector_from_json<pludux::NumericInputNode>(json.at("inputs"))
        : defaults.inputs(),
       json.contains("entryFilter")
        ? pludux::backtest::parse_entry_filter_node(json.at("entryFilter"))
        : defaults.entry_filter(),
       value_or<pludux::backtest::CallMappings>(
        json, "callFieldMappings", {})}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& setup)
  {
    auto json = Json{};
    set_optional_handle(json, aset, "strategy", setup.strategy_handle());
    json["inputs"] = vector_to_json<Json>(aset, setup.inputs());
    set_json(json, aset, "callFieldMappings", setup.call_mappings());
    json["entryFilter"] =
     pludux::backtest::serialize_entry_filter_node(setup.entry_filter());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::SystemAlternateStrategy> {
  using value_type = pludux::backtest::SystemAlternateStrategy;
  using Activation = pludux::backtest::AlternateStrategyActivation;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      if(!json.is_object()) return conversion_failed<value_type>();
      const auto defaults = value_type{};
      const auto activation = value_or<std::string>(
       json,
       "activation",
       defaults.activation() == Activation::Always
        ? "ALWAYS"
        : "PREVIOUS_STRATEGY_ENTRY_FILTERED_POSITION");
      auto activation_value = Activation::Always;
      if(activation == "PREVIOUS_STRATEGY_ENTRY_FILTERED_POSITION") {
        activation_value = Activation::Failsafe;
      } else if(activation != "ALWAYS") {
        throw std::invalid_argument{"Invalid alternate activation"};
      }
      return result_type{value_type{
       value_or<pludux::backtest::StrategySetup>(json, "setup", defaults.setup()),
       activation_value}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& alternate)
  {
    auto json = Json{};
    json["activation"] = alternate.activation() == Activation::Failsafe
                          ? "PREVIOUS_STRATEGY_ENTRY_FILTERED_POSITION"
                          : "ALWAYS";
    set_json(json, aset, "setup", alternate.setup());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::CallRecord> {
  using value_type = pludux::backtest::CallRecord;
  using result_type = jsoncons::conversion_result<value_type>;
  static bool is(const Json& json)
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      auto call = value_type{required_as<double>(json, "datetime"),
                             required_as<std::string>(json, "asset"),
                             required_as<std::string>(json, "tag"),
                             {}};
      for(const auto& [name, value] : json.at("fields").object_range()) {
        call.fields.emplace(name,
                            value.is_null()
                             ? std::numeric_limits<double>::quiet_NaN()
                             : strict_as<double>(value));
      }
      return result_type{std::move(call)};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& call)
  {
    auto fields = Json{jsoncons::json_object_arg};
    for(const auto& [name, value] : call.fields)
      fields[name] = std::isnan(value) ? Json::null() : Json{value};
    auto result = Json{jsoncons::json_object_arg};
    result["datetime"] = call.datetime;
    result["asset"] = call.asset;
    result["tag"] = call.tag;
    result["fields"] = std::move(fields);
    return result;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Call> {
  using value_type = pludux::backtest::Call;
  using result_type = jsoncons::conversion_result<value_type>;

  static bool is(const Json& json)
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       required_as<std::string>(json, "name"),
       vector_from_json<pludux::backtest::CallRecord>(json.at("records"))}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& call)
  {
    auto json = Json{jsoncons::json_object_arg};
    json["name"] = call.name();
    json["records"] = vector_to_json<Json>(aset, call.records());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::System> {
  using value_type = pludux::backtest::System;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      if(!json.is_object()) return conversion_failed<value_type>();
      const auto defaults = value_type{};
      auto system = value_type{
       value_or<std::string>(json, "name", defaults.name()),
       optional_handle_or<pludux::backtest::WatchlistStoreHandle>(
        json, "watchlist", defaults.watchlist_handle()),
       optional_handle_or<pludux::backtest::ProfileStoreHandle>(
        json, "profile", defaults.profile_handle()),
       json.contains("strategyPerformance")
        ? strategy_performance_from_json(json.at("strategyPerformance"))
        : defaults.strategy_performance(),
       value_or<pludux::backtest::StrategySetup>(
        json, "mainSetup", defaults.main_setup()),
       json.contains("failsafeStrategies")
        ? vector_from_json<pludux::backtest::SystemAlternateStrategy>(
           json.at("failsafeStrategies"))
        : defaults.alternate_strategies(),
       optional_handle_or<pludux::backtest::CallStoreHandle>(
        json, "call", defaults.call_handle())};
      if(json.contains("externalBindings")) {
        const auto& bindings = json.at("externalBindings");
        if(!bindings.is_object())
          return conversion_failed<value_type>();
        for(const auto& [reference, binding] : bindings.object_range()) {
          if(reference.empty())
            return conversion_failed<value_type>();
          system.external_bindings().emplace(
           reference,
           binding.template as<pludux::backtest::AssetStoreHandle>());
        }
      }
      return result_type{std::move(system)};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& system)
  {
    auto json = Json{};
    json["name"] = system.name();
    set_optional_handle(json, aset, "watchlist", system.watchlist_handle());
    set_optional_handle(json, aset, "profile", system.profile_handle());
    json["strategyPerformance"] =
     strategy_performance_to_json<Json>(system.strategy_performance());
    set_json(json, aset, "mainSetup", system.main_setup());
    set_optional_handle(json, aset, "call", system.call_handle());
    // Preserve the JSON field used by existing saved Systems.
    json["failsafeStrategies"] =
     vector_to_json<Json>(aset, system.alternate_strategies());
    if(!system.external_bindings().empty()) {
      auto bindings = Json{jsoncons::json_object_arg};
      for(const auto& [reference, handle] : system.external_bindings()) {
        set_json(bindings, aset, reference, handle);
      }
      json["externalBindings"] = std::move(bindings);
    }
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::PortfolioEntryComparatorOrder> {
  using value_type = pludux::backtest::PortfolioEntryComparatorOrder;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_string();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto value = json.as_string();
      if(value == "HIGHER_FIRST") {
        return result_type{value_type::HigherFirst};
      }
      if(value == "LOWER_FIRST") {
        return result_type{value_type::LowerFirst};
      }
      return conversion_failed<value_type>();
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                      const value_type& value)
  {
    return Json{value == value_type::HigherFirst ? "HIGHER_FIRST"
                                                 : "LOWER_FIRST"};
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::PortfolioEntryComparator> {
  using value_type = pludux::backtest::PortfolioEntryComparator;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      auto parser =
       pludux::backtest::make_requested_order_comparator_config_parser();
      const auto defaults = value_type{};
      return result_type{value_type{
       json.contains("expression")
        ? parser.parse_node(jsoncons::ojson{json.at("expression")})
        : defaults.expression(),
       value_or<pludux::backtest::PortfolioEntryComparatorOrder>(
        json, "order", defaults.order())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& value)
  {
    auto parser =
     pludux::backtest::make_requested_order_comparator_config_parser();
    auto json = Json{};
    json["expression"] = parser.serialize_node(value.expression());
    set_json(json, aset, "order", value.order());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Portfolio> {
  using value_type = pludux::backtest::Portfolio;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<std::string>(json, "name", defaults.name()),
       value_or<double>(json, "initialCapital", defaults.initial_capital()),
       optional_handle_or<pludux::backtest::MarketStoreHandle>(
        json, "market", defaults.market_handle()),
       optional_handle_or<pludux::backtest::BrokerStoreHandle>(
        json, "broker", defaults.broker_handle()),
       value_or<std::uint32_t>(
        json, "maximumOpenTrades", defaults.maximum_open_trades()),
       value_or<std::uint32_t>(
        json, "maximumCombinedLayers", defaults.maximum_combined_layers()),
       json.contains("entryComparators")
        ? vector_from_json<pludux::backtest::PortfolioEntryComparator>(
           json.at("entryComparators"))
        : defaults.entry_comparators(),
       json.contains("systems")
        ? vector_from_json<pludux::backtest::SystemStoreHandle>(
           json.at("systems"))
        : defaults.system_handles(),
       json.contains("intrabarPath")
        ? pludux::backtest::parse_intrabar_path(
           strict_as<std::string>(json.at("intrabarPath")))
        : defaults.intrabar_path()}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& portfolio)
  {
    auto json = Json{};
    json["name"] = portfolio.name();
    json["initialCapital"] = portfolio.initial_capital();
    set_optional_handle(json, aset, "market", portfolio.market_handle());
    set_optional_handle(json, aset, "broker", portfolio.broker_handle());
    json["maximumOpenTrades"] = portfolio.maximum_open_trades();
    json["maximumCombinedLayers"] = portfolio.maximum_combined_layers();
    json["intrabarPath"] =
     pludux::backtest::serialize_intrabar_path(portfolio.intrabar_path());
    json["entryComparators"] =
     vector_to_json<Json>(aset, portfolio.entry_comparators());
    json["systems"] = vector_to_json<Json>(aset, portfolio.system_handles());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::StoreDescriptor> {
  using value_type = pludux::backtest::StoreDescriptor;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      auto portfolio_results_resolver = pludux::backtest::StoreDataResolver<
       pludux::backtest::PortfolioResults,
       pludux::backtest::PortfolioStoreHandle>{};

      return result_type{value_type{
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::System,
        pludux::backtest::SystemStoreHandle>>(json, "systemStoreDataResolver"),
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::Portfolio,
        pludux::backtest::PortfolioStoreHandle>>(json,
                                                 "portfolioStoreDataResolver"),
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::Asset,
        pludux::backtest::AssetStoreHandle>>(json, "assetStoreDataResolver"),
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::Watchlist,
        pludux::backtest::WatchlistStoreHandle>>(json,
                                                 "watchlistStoreDataResolver"),
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::Strategy,
        pludux::backtest::StrategyStoreHandle>>(json,
                                                "strategyStoreDataResolver"),
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::Market,
        pludux::backtest::MarketStoreHandle>>(json, "marketStoreDataResolver"),
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::Broker,
        pludux::backtest::BrokerStoreHandle>>(json, "brokerStoreDataResolver"),
       required_as<pludux::backtest::StoreDataResolver<
        pludux::backtest::Profile,
        pludux::backtest::ProfileStoreHandle>>(json,
                                               "profileStoreDataResolver"),
       std::move(portfolio_results_resolver),
       value_or<
        pludux::backtest::StoreDataResolver<pludux::backtest::Call,
                                            pludux::backtest::CallStoreHandle>>(
        json, "callResourceResolver", {})}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& descriptor)
  {
    auto json = Json{};
    set_json(json,
             aset,
             "systemStoreDataResolver",
             descriptor.system_store_data_resolver());
    set_json(json,
             aset,
             "portfolioStoreDataResolver",
             descriptor.portfolio_store_data_resolver());
    set_json(json,
             aset,
             "assetStoreDataResolver",
             descriptor.asset_store_data_resolver());
    set_json(json,
             aset,
             "watchlistStoreDataResolver",
             descriptor.watchlist_store_data_resolver());
    set_json(json,
             aset,
             "strategyStoreDataResolver",
             descriptor.strategy_store_data_resolver());
    set_json(json,
             aset,
             "marketStoreDataResolver",
             descriptor.market_store_data_resolver());
    set_json(json,
             aset,
             "brokerStoreDataResolver",
             descriptor.broker_store_data_resolver());
    set_json(json,
             aset,
             "profileStoreDataResolver",
             descriptor.profile_store_data_resolver());
    set_json(json, aset, "callResourceResolver", descriptor.call_resolver());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::StoreArena> {
  using value_type = pludux::backtest::StoreArena;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       vector_from_json<pludux::backtest::System>(json.at("systems")),
       vector_from_json<pludux::backtest::Portfolio>(json.at("portfolios")),
       vector_from_json<pludux::backtest::Asset>(json.at("assets")),
       vector_from_json<pludux::backtest::Watchlist>(json.at("watchlists")),
       strategies_from_json(json.at("strategies")),
       vector_from_json<pludux::backtest::Market>(json.at("markets")),
       vector_from_json<pludux::backtest::Broker>(json.at("brokers")),
       vector_from_json<pludux::backtest::Profile>(json.at("profiles")),
       {},
       json.contains("callResources")
        ? vector_from_json<pludux::backtest::Call>(json.at("callResources"))
        : std::vector<pludux::backtest::Call>{}}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& arena)
  {
    auto json = Json{};
    json["systems"] = vector_to_json<Json>(aset, arena.systems());
    json["portfolios"] = vector_to_json<Json>(aset, arena.portfolios());
    json["assets"] = vector_to_json<Json>(aset, arena.assets());
    json["watchlists"] = vector_to_json<Json>(aset, arena.watchlists());
    json["strategies"] = strategies_to_json<Json>(aset, arena.strategies());
    json["markets"] = vector_to_json<Json>(aset, arena.markets());
    json["brokers"] = vector_to_json<Json>(aset, arena.brokers());
    json["profiles"] = vector_to_json<Json>(aset, arena.profiles());
    json["callResources"] = vector_to_json<Json>(aset, arena.calls());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::backtest::Store> {
  using value_type = pludux::backtest::Store;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       required_as<pludux::backtest::StoreDescriptor>(json, "descriptor"),
       required_as<pludux::backtest::StoreArena>(json, "arena")}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& store)
  {
    auto json = Json{};
    set_json(json, aset, "descriptor", store.descriptor());
    set_json(json, aset, "arena", store.arena());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::apps::PortfolioStrategySelection> {
  using value_type = pludux::apps::PortfolioStrategySelection;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       required_as<pludux::backtest::PortfolioStoreHandle>(json, "portfolio"),
       {{required_as<pludux::backtest::SystemStoreHandle>(json, "system"),
         required_as<pludux::backtest::AssetStoreHandle>(json, "asset")},
        required_as<std::uint32_t>(json, "strategy")},
       value_or<bool>(json, "active", true)}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& selection)
  {
    auto json = Json{};
    set_json(json, aset, "portfolio", selection.portfolio_handle);
    set_json(json, aset, "system", selection.strategy.run.system_handle);
    set_json(json, aset, "asset", selection.strategy.run.asset_handle);
    json["strategy"] = selection.strategy.strategy_index;
    json["active"] = selection.active;
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::apps::PortfolioStrategySelections> {
  using value_type = pludux::apps::PortfolioStrategySelections;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_array();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{value_type{
       vector_from_json<pludux::apps::PortfolioStrategySelection>(json)}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& selections)
  {
    return vector_to_json<Json>(aset, selections.selections());
  }
};

template<typename Json>
struct json_traits<Json, pludux::apps::DocumentState> {
  using value_type = pludux::apps::DocumentState;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      return result_type{
       value_type{vector_from_json<pludux::backtest::PortfolioStoreHandle>(
                   json.at("portfolioHandles")),
                  vector_from_json<pludux::backtest::SystemStoreHandle>(
                   json.at("systemHandles")),
                  vector_from_json<pludux::backtest::AssetStoreHandle>(
                   json.at("assetHandles")),
                  vector_from_json<pludux::backtest::WatchlistStoreHandle>(
                   json.at("watchlistHandles")),
                  vector_from_json<pludux::backtest::StrategyStoreHandle>(
                   json.at("strategyHandles")),
                  vector_from_json<pludux::backtest::MarketStoreHandle>(
                   json.at("marketHandles")),
                  vector_from_json<pludux::backtest::BrokerStoreHandle>(
                   json.at("brokerHandles")),
                  vector_from_json<pludux::backtest::ProfileStoreHandle>(
                   json.at("profileHandles")),
                  json.contains("callResourceHandles")
                   ? vector_from_json<pludux::backtest::CallStoreHandle>(
                      json.at("callResourceHandles"))
                   : std::vector<pludux::backtest::CallStoreHandle>{}}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& document_state)
  {
    auto json = Json{};
    json["portfolioHandles"] =
     vector_to_json<Json>(aset, document_state.portfolio_handles());
    json["systemHandles"] =
     vector_to_json<Json>(aset, document_state.system_handles());
    json["assetHandles"] =
     vector_to_json<Json>(aset, document_state.asset_handles());
    json["watchlistHandles"] =
     vector_to_json<Json>(aset, document_state.watchlist_handles());
    json["strategyHandles"] =
     vector_to_json<Json>(aset, document_state.strategy_handles());
    json["marketHandles"] =
     vector_to_json<Json>(aset, document_state.market_handles());
    json["brokerHandles"] =
     vector_to_json<Json>(aset, document_state.broker_handles());
    json["profileHandles"] =
     vector_to_json<Json>(aset, document_state.profile_handles());
    json["callResourceHandles"] =
     vector_to_json<Json>(aset, document_state.call_handles());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::apps::ViewState> {
  using value_type = pludux::apps::ViewState;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      const auto defaults = value_type{};
      return result_type{value_type{
       value_or<std::string>(
        json, "imguiIniSettings", defaults.imgui_ini_settings()),
       optional_handle_or<pludux::backtest::PortfolioStoreHandle>(
        json, "selectedPortfolioHandle", defaults.selected_portfolio_handle()),
       value_or<pludux::apps::PortfolioStrategySelections>(
        json,
        "portfolioStrategySelections",
        defaults.portfolio_strategy_selections()),
       optional_handle_or<pludux::backtest::SystemStoreHandle>(
        json, "selectedSystemHandle", defaults.selected_system_handle()),
       optional_handle_or<pludux::backtest::StrategyStoreHandle>(
        json, "selectedStrategyHandle", defaults.selected_strategy_handle())}};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& view_state)
  {
    auto json = Json{};
    json["imguiIniSettings"] = view_state.imgui_ini_settings();
    set_optional_handle(json,
                        aset,
                        "selectedPortfolioHandle",
                        view_state.selected_portfolio_handle());
    set_json(json,
             aset,
             "portfolioStrategySelections",
             view_state.portfolio_strategy_selections());
    set_optional_handle(
     json, aset, "selectedSystemHandle", view_state.selected_system_handle());
    set_optional_handle(json,
                        aset,
                        "selectedStrategyHandle",
                        view_state.selected_strategy_handle());
    return json;
  }
};

template<typename Json>
struct json_traits<Json, pludux::apps::ApplicationState> {
  using value_type = pludux::apps::ApplicationState;
  using result_type = jsoncons::conversion_result<value_type>;

  static constexpr bool is_compatible = true;

  static constexpr bool is(const Json& json) noexcept
  {
    return json.is_object();
  }

  template<typename Alloc, typename TempAlloc>
  static result_type try_as(const jsoncons::allocator_set<Alloc, TempAlloc>&,
                            const Json& json)
  {
    try {
      auto app_state = value_type{
       required_as<pludux::backtest::Store>(json, "store"),
       required_as<pludux::apps::DocumentState>(json, "documentState"),
       value_or<pludux::apps::ViewState>(json, "viewState", {})};

      if(required_as<std::string>(json, "$version") != PLUDUX_VERSION) {
        for(const auto handle : app_state.get_portfolio_handles()) {
          app_state.store().get_or_create_portfolio_results(handle);
        }
        app_state.reset_all_portfolios();
      }

      return result_type{std::move(app_state)};
    } catch(...) {
      return conversion_failed<value_type>();
    }
  }

  template<typename Alloc, typename TempAlloc>
  static Json to_json(const jsoncons::allocator_set<Alloc, TempAlloc>& aset,
                      const value_type& app_state)
  {
    auto json = Json{};
    json["$version"] = std::string{PLUDUX_VERSION};
    set_json(json, aset, "store", app_state.store());
    set_json(json, aset, "documentState", app_state.document_state());
    set_json(json, aset, "viewState", app_state.view_state());
    return json;
  }
};

} // namespace jsoncons::reflect

export namespace pludux::apps {

void save_application_state_json(std::ostream& out_stream,
                                 const ApplicationState& app_state)
{
  auto root = jsoncons::ojson{};
  root["pludux"] =
   jsoncons::reflect::json_traits<jsoncons::ojson, ApplicationState>::to_json(
    jsoncons::make_alloc_set(), app_state);

  out_stream << root.to_string();
}

auto load_application_state_json(std::istream& in_stream) -> ApplicationState
{
  const auto root_json = jsoncons::ojson::parse(
   in_stream, jsoncons::json_options{}.allow_comments(false));
  return root_json.at("pludux").as<ApplicationState>();
}

} // namespace pludux::apps
