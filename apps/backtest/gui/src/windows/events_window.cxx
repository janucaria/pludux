module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "../scope_results.hpp"

export module pludux.apps.backtest:windows.events_window;

import pludux.backtest;
import pludux.apps.backtest.application_state;
import :window_context;

export namespace pludux::apps {

class EventsWindow {
  using Type = backtest::TradeEvent::Type;

  struct EventKind {
    Type type;
    const char* name;
  };
  static constexpr std::array kinds = {
   EventKind{Type::entry, "Entry"},
   EventKind{Type::scale_in, "Scale in"},
   EventKind{Type::scale_out, "Scale out"},
   EventKind{Type::exit_signal, "Signal exit"},
   EventKind{Type::stop_loss, "Stop loss"},
   EventKind{Type::take_profit, "Take profit"},
   EventKind{Type::rejected_insufficient_cash, "Insufficient cash"},
   EventKind{Type::rejected_maximum_open_trades, "Maximum open trades"},
   EventKind{Type::rejected_maximum_combined_layers,
             "Maximum combined layers"}};

  backtest::PortfolioStoreHandle portfolio_;
  std::optional<Type> type_;

public:
  void render(this EventsWindow& self, WindowContext& context)
  {
    if(ImGui::Begin("Events")) {
      self.render_contents(context.app_state());
    }
    ImGui::End();
  }

private:
  void render_contents(this EventsWindow& self, const ApplicationState& state)
  {
    const auto handle = state.selected_portfolio_handle();
    if(self.portfolio_ != handle) {
      self.portfolio_ = handle;
      self.type_.reset();
    }
    const auto* portfolio = state.get_portfolio_if_present(handle);
    if(!portfolio) {
      ImGui::TextDisabled("Select a Portfolio to view its execution events.");
      return;
    }
    const auto selected = state.selected_portfolio_strategy();
    if(!state.is_portfolio_ready(*portfolio)) {
      ImGui::TextDisabled("Portfolio setup is incomplete.");
      return;
    }
    const auto* current = state.get_portfolio_results_if_present(handle);
    if(current && ImGui::CollapsingHeader("Call attempts")) {
      render_call_attempts(state, *current, selected);
    }
    if(!current || current->events().empty()) {
      ImGui::TextDisabled("No execution events recorded.");
      return;
    }
    const auto& results = *current;
    self.render_filter();
    const auto matches = scope_event_indices(results, selected, self.type_);
    const auto count = matches.size();
    if(count == 0) {
      ImGui::TextDisabled("No matching events.");
      return;
    }
    if(!ImGui::BeginTable("events",
                          8,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
                           ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY |
                           ImGuiTableFlags_SizingFixedFit)) {
      return;
    }
    for(auto column : {"Time", "System", "Strategy", "Asset"}) {
      ImGui::TableSetupColumn(column);
    }
    const auto event_width =
     ImGui::CalcTextSize("Rejected \xC2\xB7 Maximum combined layers").x;
    ImGui::TableSetupColumn(
     "Event", ImGuiTableColumnFlags_WidthFixed, event_width);
    for(auto column : {"Quantity", "Price", "Cash (required / available)"}) {
      ImGui::TableSetupColumn(column);
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(count));
    while(clipper.Step()) {
      for(int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
        const auto ref = results.events()[matches[row]];
        const auto& run = results.backtests()[ref.backtest_index];
        render_row(state,
                   run,
                   run.timeline().trade_events(ref.bar_index)[ref.event_index]);
      }
    }
    ImGui::EndTable();
  }

  static auto call_outcome(const backtest::PositionSizingDecision& decision)
   -> const char*
  {
    using Outcome = backtest::PositionSizingDecisionOutcome;
    switch(decision.outcome) {
    case Outcome::Executed:
      return "Filled";
    case Outcome::ShadowOnly:
      return "Hypothetical only";
    case Outcome::EntryFiltered:
      return "Entry Filter";
    case Outcome::AlternateInactive:
      return "Inactive Alternate Strategy";
    case Outcome::NoPositiveSize:
      return "No positive size";
    case Outcome::DrawdownSuppressed:
      return "Drawdown limit";
    case Outcome::SizingLimitTooSmall:
      return "Sizing limit";
    case Outcome::MaximumOpenTrades:
      return "Maximum open trades";
    case Outcome::MaximumCombinedLayers:
      return "Maximum combined layers";
    case Outcome::InsufficientCash:
      return "Insufficient cash";
    }
    return "Unknown";
  }

  static void render_call_attempts(const ApplicationState& state,
                                   const auto& results,
                                   const auto& selected)
  {
    if(!ImGui::BeginTable("call-attempts",
                          8,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX |
                           ImGuiTableFlags_ScrollY |
                           ImGuiTableFlags_SizingFixedFit,
                          ImVec2{0, ImGui::GetTextLineHeightWithSpacing() * 8}))
      return;
    for(const auto* label : {"Time",
                             "System",
                             "Strategy",
                             "Asset",
                             "Call / Record",
                             "Direction",
                             "Open",
                             "Outcome"})
      ImGui::TableSetupColumn(label);
    ImGui::TableHeadersRow();
    for(const auto& run : results.backtests()) {
      if(selected && run.key() != selected->run)
        continue;
      const auto& timeline = run.timeline();
      for(auto bar = timeline.size(); bar > 0; --bar) {
        for(const auto& decision :
            timeline.position_sizing_decisions(bar - 1)) {
          if(!decision.call_row ||
             (selected && selected->strategy_index != decision.strategy_index))
            continue;
          const auto& system = state.get_system(run.system_handle());
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(
           format_datetime(
            static_cast<std::time_t>(timeline.market_timestamp(bar - 1)))
            .c_str());
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(system.name().c_str());
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(
           state.get_strategy(system.strategy_handle(decision.strategy_index))
            .name()
            .c_str());
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(
           state.get_asset(run.asset_handle()).name().c_str());
          ImGui::TableNextColumn();
          ImGui::Text(
           "%s / %zu", decision.call_table.c_str(), decision.call_row);
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(
           decision.direction == backtest::StrategyDirection::Long ? "Long"
                                                                   : "Short");
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(
           std::format("{}", decision.entry_price).c_str());
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(call_outcome(decision));
        }
      }
    }
    ImGui::EndTable();
  }

  void render_filter(this EventsWindow& self)
  {
    ImGui::SetNextItemWidth(190);
    if(ImGui::BeginCombo("Event",
                         self.type_ ? kind_name(*self.type_) : "All events")) {
      if(ImGui::Selectable("All events", !self.type_)) {
        self.type_.reset();
      }
      for(const auto& kind : kinds) {
        if(ImGui::Selectable(kind.name, self.type_ == kind.type)) {
          self.type_ = kind.type;
        }
      }
      ImGui::EndCombo();
    }
  }

  static constexpr auto kind_name(Type type) -> const char*
  {
    for(const auto& kind : kinds) {
      if(type == kind.type) {
        return kind.name;
      }
    }
    return "Unknown event";
  }

  static void render_row(const ApplicationState& state,
                         const backtest::BacktestResults& run,
                         const backtest::TradeEvent& event)
  {
    const auto* system = state.get_system_if_present(run.system_handle());
    const auto* strategy =
     system && event.strategy_index() < system->strategy_count()
      ? state.get_strategy_if_present(
         system->strategy_handle(event.strategy_index()))
      : nullptr;
    const auto* asset = state.get_asset_if_present(run.asset_handle());
    const auto side =
     event.is_rejected()                                          ? "Rejected"
     : event.position_size_after() > event.position_size_before() ? "Buy"
                                                                  : "Sell";
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(format_datetime(event.timestamp()).c_str());
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(system ? system->name().c_str() : "Missing System");
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(strategy ? strategy->name().c_str()
                                    : "Missing Strategy");
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(asset ? asset->name().c_str() : "Missing Asset");
    ImGui::TableNextColumn();
    const auto partial =
     event.is_scale_out() && event.type() != Type::scale_out;
    ImGui::Text("%s \xC2\xB7 %s%s",
                side,
                partial ? "Scale out \xC2\xB7 " : "",
                kind_name(event.type()));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(
     std::format("{}", std::abs(event.position_size())).c_str());
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(std::format("{}", event.price()).c_str());
    ImGui::TableNextColumn();
    if(event.type() == Type::rejected_insufficient_cash) {
      ImGui::Text("%s / %s",
                  format_currency(event.rejection_required_cash()).c_str(),
                  format_currency(event.rejection_available_cash()).c_str());
    }
  }
};

} // namespace pludux::apps
