module;

#include <cstdint>
#include <istream>
#include <ostream>
#include <string>
#include <utility>

#include <jsoncons/json.hpp>
#include <jsoncons/reflect/json_traits.hpp>

export module pludux.apps.backtest.serialization;

import pludux.backtest;
import pludux.apps.backtest.portfolio_strategy_selections;

import pludux.backtest.workspace_io;
import pludux.apps.backtest.view_state;
import pludux.apps.backtest.application_state;

using namespace pludux::backtest::workspace_json;

export namespace jsoncons::reflect {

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

} // namespace jsoncons::reflect

export namespace pludux::apps {

void save_application_state_json(std::ostream& out_stream,
                                 const ApplicationState& app_state)
{
  auto view =
   jsoncons::reflect::json_traits<jsoncons::ojson, ViewState>::to_json(
    jsoncons::make_alloc_set(), app_state.view_state());
  backtest::save_workspace_json(
   out_stream, app_state.workspace(), std::move(view));
}

auto load_application_state_json(std::istream& in_stream) -> ApplicationState
{
  auto file = backtest::load_workspace_json(in_stream);
  auto view =
   file.view_state ? strict_as<ViewState>(*file.view_state) : ViewState{};
  return ApplicationState{std::move(file.workspace), std::move(view)};
}

} // namespace pludux::apps
