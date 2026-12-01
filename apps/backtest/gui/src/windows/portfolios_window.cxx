module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../scope_results.hpp"
#include "../ui/pludux_icons.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

export module pludux.apps.backtest:windows.portfolios_window;

import pludux.backtest;
import pludux.apps.backtest.portfolio_strategy_selections;
import :series_node_editor;
import :ui.widgets;
import :window_context;

export namespace pludux::apps {

class PortfoliosWindow {
public:
  void render(this PortfoliosWindow& self, WindowContext& context)
  {
    ImGui::Begin("Portfolios");
    if(self.editor_open_) {
      self.render_editor(context);
    } else {
      self.render_list(context);
    }
    ImGui::End();
  }

  void discard_draft(this PortfoliosWindow& self) noexcept
  {
    self.editor_open_ = false;
    self.editing_.reset();
    self.editing_handle_.reset();
  }

private:
  std::optional<backtest::PortfolioStoreHandle> editing_handle_;
  std::shared_ptr<backtest::Portfolio> editing_;
  ImGuiTextFilter filter_;
  ImGuiTextFilter strategy_picker_filter_;
  ui::SeriesNodeEditor series_node_editor_{
   ui::SeriesNodeCatalog::PortfolioComparator};
  bool editor_open_{};

  struct StrategyRow {
    PortfolioStrategyKey key;
    std::string label;
    bool valid{};
    bool removed{};
  };

  static auto make_editable_portfolio(backtest::Portfolio portfolio)
   -> std::shared_ptr<backtest::Portfolio>
  {
    if(portfolio.maximum_open_trades() == 0) {
      portfolio.maximum_open_trades(1);
    }
    return std::make_shared<backtest::Portfolio>(std::move(portfolio));
  }

  static auto setup_rows(const ApplicationState& app_state,
                         const backtest::Portfolio& portfolio)
    -> std::vector<StrategyRow>
  {
    auto rows = std::vector<StrategyRow>{};
    const auto strategies = app_state.expanded_system_strategies(portfolio);
    rows.reserve(strategies.ordered.size());
    for(auto index = std::size_t{}; index < strategies.ordered.size(); ++index) {
      const auto key = strategies.ordered[index];
      const auto removed = index >= strategies.first_removed_index;
      const auto* system = app_state.get_system_if_present(key.run.system_handle);
      if(!system) {
        rows.push_back({key, "Missing System", false});
        continue;
      }

      const auto strategy_label =
       key.strategy_index == 0
        ? std::string{"Main Strategy"}
        : std::format("Alternate Strategy {}", key.strategy_index);
      const auto* asset = app_state.get_asset_if_present(key.run.asset_handle);
      const auto* strategy =
       key.strategy_index < system->strategy_count()
        ? app_state.get_strategy_if_present(
         system->strategy_handle(key.strategy_index))
        : nullptr;
      const auto* profile = app_state.get_profile_if_present(system->profile_handle());
      rows.push_back(
       {key,
        std::format("{} — {} — {}: {} / {}{}",
                     system->name().empty() ? "Unnamed" : system->name(),
                    asset ? asset->name() : "Missing Asset",
                     strategy_label,
                     strategy ? strategy->name() : "Missing Strategy",
                    profile ? profile->name() : "Missing Profile",
                    removed ? " (Removed from Watchlist)" : ""),
         asset && strategy && profile,
        removed});
    }
    return rows;
  }

  void render_list(this PortfoliosWindow& self, WindowContext& context)
  {
    auto& app_state = context.app_state();
    if(ImGui::Button(PLUDUX_ICON_ADD " New Portfolio")) {
      auto portfolio = backtest::Portfolio{};
      if(!app_state.get_market_handles().empty()) {
        portfolio.market_handle(app_state.get_market_handles().front());
      }
      if(!app_state.get_broker_handles().empty()) {
        portfolio.broker_handle(app_state.get_broker_handles().front());
      }
      self.editing_handle_.reset();
      self.editing_ = self.make_editable_portfolio(std::move(portfolio));
      self.editor_open_ = true;
      return;
    }

    ImGui::Spacing();
    ui::search_filter(self.filter_, "##portfolios_search");
    ImGui::BeginChild("item view", ImVec2(0, 0));

    const auto& portfolio_handles = app_state.get_portfolio_handles();
    const auto duplicates =
     app_state.duplicate_resource_names<backtest::PortfolioStoreHandle>();
    auto visible_portfolio_count = std::size_t{};
    for(auto index = std::size_t{}; index < portfolio_handles.size(); ++index) {
      const auto handle = portfolio_handles[index];
      const auto* portfolio = app_state.get_portfolio_if_present(handle);
      if(!portfolio) {
        continue;
      }

      const auto portfolio_matches =
       self.filter_.PassFilter(portfolio->name().c_str());
      const auto rows = self.setup_rows(app_state, *portfolio);
      auto child_matches = false;
      for(const auto& row : rows) {
        child_matches =
         child_matches || self.filter_.PassFilter(row.label.c_str());
      }
      if(!portfolio_matches && !child_matches) {
        continue;
      }
      ++visible_portfolio_count;

      ImGui::PushID(static_cast<int>(handle.slot_index()));
      ImGui::PushID(static_cast<int>(handle.generation()));
      const auto selected = app_state.selected_portfolio_handle() == handle;
      const auto selected_setup = selected
                                   ? app_state.selected_portfolio_strategy()
                                   : std::optional<PortfolioStrategyKey>{};
      const auto force_open_for_filter =
       self.filter_.IsActive() && child_matches;
      if(force_open_for_filter) {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
      }
      const auto row_start = ImGui::GetCursorScreenPos();
      const auto row_width = ImGui::GetContentRegionAvail().x;
      ImGui::SetNextItemAllowOverlap();
      auto tree_flags =
       ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_FramePadding |
       ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
       ImGuiTreeNodeFlags_SpanAvailWidth;
      if(selected) {
        tree_flags |= ImGuiTreeNodeFlags_Selected;
      }
      const auto has_draft = self.editing_handle_ == handle && self.editing_ &&
                             !self.same_portfolio(*self.editing_, *portfolio);
      auto label = WindowContext::resource_label(portfolio->name(), duplicates);
      if(has_draft) {
        label += " (Unsaved)";
      }
      const auto open =
       ImGui::TreeNodeEx("##portfolio", tree_flags, "%s", label.c_str());
      const auto row_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
      const auto arrow_toggled = ImGui::IsItemToggledOpen();
      const auto has_valid_child =
       std::ranges::any_of(rows, &StrategyRow::valid);
      const auto scope_needs_update =
       selected && selected_setup.has_value() != (open && has_valid_child);
      const auto portfolio_ready = app_state.is_portfolio_ready(*portfolio);
      const auto action = ui::resource_row_actions(row_start,
                                                   row_width,
                                                   index,
                                                   portfolio_handles.size(),
                                                   true,
                                                   portfolio_ready);
      if(action == ui::ResourceRowAction::Edit) {
        if(self.editing_handle_ != handle || !self.editing_) {
          self.editing_handle_ = handle;
          self.editing_ = self.make_editable_portfolio(*portfolio);
        }
        self.editor_open_ = true;
      } else if(action == ui::ResourceRowAction::Duplicate) {
        context.push_edit("Duplicate Portfolio",
                          [handle](ApplicationState& state) {
                            auto copy = state.get_portfolio(handle);
                            copy.name(
                             state.copy_resource_name<
                              backtest::PortfolioStoreHandle>(copy.name()));
                            state.add_portfolio(std::move(copy));
                          });
      } else if(action == ui::ResourceRowAction::Rerun) {
        context.push_edit("Rerun Portfolio", [handle](ApplicationState& state) {
          state.rerun_portfolio(handle);
        });
      } else if(action == ui::ResourceRowAction::MoveUp) {
        context.push_edit("Move Portfolio Up",
                          [index](ApplicationState& state) {
                            state.reorder_list_portfolio(index, index - 1);
                          });
      } else if(action == ui::ResourceRowAction::MoveDown) {
        context.push_edit("Move Portfolio Down",
                          [index](ApplicationState& state) {
                            state.reorder_list_portfolio(index, index + 1);
                          });
      } else if(action == ui::ResourceRowAction::Delete) {
        context.push_edit(
         "Delete Portfolio",
         [handle](ApplicationState& state) { state.remove_portfolio(handle); });
      } else if(row_clicked || arrow_toggled || scope_needs_update) {
        const auto explicit_selection = row_clicked || arrow_toggled;
        context.push_view_action(
         [handle, open, explicit_selection](ApplicationState& state) {
           if(explicit_selection ||
              state.selected_portfolio_handle() == handle) {
             state.select_portfolio_context(handle, open);
           }
         });
      }
      if(!portfolio_ready) {
        for(const auto system_handle : portfolio->system_handles()) {
          if(const auto* system =
              app_state.get_system_if_present(system_handle)) {
            const auto error = app_state.external_configuration_error(*system);
            if(!error.empty())
              ui::validation_message(error.c_str());
          }
        }
      }
      if(open) {
        const auto* results = app_state.get_portfolio_results_if_present(handle);
        for(const auto& row : rows) {
          if(!portfolio_matches &&
             !self.filter_.PassFilter(row.label.c_str())) {
            continue;
          }

          ImGui::PushID(
           static_cast<int>(row.key.run.system_handle.slot_index()));
          ImGui::PushID(
           static_cast<int>(row.key.run.system_handle.generation()));
          ImGui::PushID(
           static_cast<int>(row.key.run.asset_handle.slot_index()));
          ImGui::PushID(
           static_cast<int>(row.key.run.asset_handle.generation()));
          ImGui::PushID(static_cast<int>(row.key.strategy_index));
          const auto child_selected =
           selected_setup && *selected_setup == row.key;
          if(row.valid) {
            if(row.removed) {
              ImGui::PushStyleColor(
               ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            }
            const auto* run = results ? results->backtest(row.key.run) : nullptr;
            bool icon_clicked = false;
            if(run && !run->timeline().empty()) {
              const auto is_open =
               has_open_position(run->timeline(), row.key.strategy_index);
              ImGui::TextUnformatted(is_open ? PLUDUX_ICON_OPEN_POSITION
                                            : PLUDUX_ICON_FLAT_POSITION);
              icon_clicked = ImGui::IsItemClicked();
              ImGui::SetItemTooltip("%s", is_open ? "Open position"
                                                  : "Flat position");
              ImGui::SameLine();
            }
            if(ImGui::Selectable(row.label.c_str(), child_selected) ||
               icon_clicked) {
              context.push_view_action(
               [handle, key = row.key](ApplicationState& state) {
                 state.select_portfolio_strategy(handle, key);
               });
            }
            if(row.removed) {
              ImGui::PopStyleColor();
            }
          } else {
            ImGui::BeginDisabled();
            ImGui::Selectable(row.label.c_str(), false);
            ImGui::EndDisabled();
          }
          ImGui::PopID();
          ImGui::PopID();
          ImGui::PopID();
          ImGui::PopID();
          ImGui::PopID();
        }
        ImGui::TreePop();
      }
      ImGui::Separator();
      ImGui::PopID();
      ImGui::PopID();
    }

    if(portfolio_handles.empty()) {
      ImGui::TextDisabled("No portfolios yet. Create one to get started.");
    } else if(visible_portfolio_count == 0) {
      ImGui::TextDisabled("No portfolios match this search.");
    }

    ImGui::EndChild();
  }

  void render_editor(this PortfoliosWindow& self, WindowContext& context)
  {
    auto& app_state = context.app_state();
    auto& portfolio = *self.editing_;

    ImGui::BeginGroup();
    ImGui::BeginChild("item view",
                      ImVec2(0, -ImGui::GetFrameHeightWithSpacing()));
    ImGui::TextUnformatted(self.editing_handle_ ? "Edit Portfolio"
                                                : "Add New Portfolio");
    ImGui::Separator();

    ui::form_section(
     "Portfolio Account",
     "Configure the shared capital, market, broker, and account policies.");
    auto name = portfolio.name();
    ui::field_label("Name");
    ImGui::InputTextWithHint("##portfolio_name", "Unnamed", &name);
    portfolio.name(std::move(name));

    auto capital = portfolio.initial_capital();
    ui::field_label("Initial capital");
    if(ImGui::InputDouble("##portfolio_capital", &capital, 100.0, 1000.0) &&
       std::isfinite(capital) && capital >= 0.0) {
      portfolio.initial_capital(capital);
    }

    self.market_combo(app_state, portfolio);
    self.broker_combo(app_state, portfolio);

    auto maximum_open_trades = portfolio.maximum_open_trades();
    ui::field_label("Maximum open trades");
    constexpr auto step = std::uint32_t{1};
    if(ImGui::InputScalar("##portfolio_maximum_open_trades",
                          ImGuiDataType_U32,
                          &maximum_open_trades,
                          &step)) {
      portfolio.maximum_open_trades(std::max(maximum_open_trades, step));
    }

    auto maximum_combined_layers = portfolio.maximum_combined_layers();
    ui::field_label("Maximum combined layers");
    if(ImGui::InputScalar("##portfolio_maximum_combined_layers",
                          ImGuiDataType_U32,
                          &maximum_combined_layers,
                          &step)) {
      portfolio.maximum_combined_layers(
       std::max(maximum_combined_layers, step));
    }

    ui::form_section("Execution",
                     "Set how price moves through a candle for all Strategies "
                     "in this Portfolio.");
    self.intrabar_path_combo(portfolio);

    ui::form_section(
     "Entry Comparators",
     "Compare prepared requested orders in sequence using Requested Order "
     "values, the requesting Strategy's Strategy Performance snapshot, and asset "
     "OHLCV or custom DATA. Current Close sees the completed current bar. Next "
     "Open sees the previous completed bar; use Requested Order Price for the "
     "executable open. The first unequal value determines priority; complete "
     "ties use ordered System and Watchlist Asset order.");
    auto& comparators = portfolio.entry_comparators();
    if(comparators.empty()) {
      ImGui::TextDisabled(
       "No comparators configured. Entry requests use ordered System and "
       "Watchlist Asset order.");
      ImGui::Spacing();
    }
    auto comparator_index = std::size_t{};
    while(comparator_index < comparators.size()) {
      ImGui::PushID(static_cast<int>(comparator_index));
      ImGui::BeginChild("comparator",
                        ImVec2{0.0f, 0.0f},
                        ImGuiChildFlags_Borders |
                         ImGuiChildFlags_AutoResizeY);
      ImGui::Text("Priority %zu", comparator_index + 1);
      ImGui::SameLine();
      ImGui::TextDisabled(
       comparator_index == 0 ? "(evaluated first)" : "(tie-breaker)");

      const auto actions_start = ImGui::GetCursorScreenPos();
      const auto available_width = ImGui::GetContentRegionAvail().x;
      const auto& style = ImGui::GetStyle();
      const auto button_width = [&](const char* label) {
        return ImGui::CalcTextSize(label).x + (2.0f * style.FramePadding.x);
      };
      const auto actions_width =
       button_width(PLUDUX_ICON_MOVE_UP "##move_up") +
       button_width(PLUDUX_ICON_MOVE_DOWN "##move_down") +
       button_width(PLUDUX_ICON_COPY "##duplicate") +
       button_width(PLUDUX_ICON_DELETE "##remove") +
       (3.0f * style.ItemSpacing.x);
      ImGui::SetCursorScreenPos(
       ImVec2{std::max(actions_start.x,
                       actions_start.x + available_width - actions_width),
              actions_start.y});

      enum class ComparatorAction { None, MoveUp, MoveDown, Duplicate, Remove };
      auto action = ComparatorAction::None;
      ImGui::BeginDisabled(comparator_index == 0);
      if(ui::icon_button(PLUDUX_ICON_MOVE_UP "##move_up", "Move up")) {
        action = ComparatorAction::MoveUp;
      }
      ImGui::EndDisabled();
      ImGui::SameLine();
      ImGui::BeginDisabled(comparator_index + 1 == comparators.size());
      if(ui::icon_button(PLUDUX_ICON_MOVE_DOWN "##move_down", "Move down")) {
        action = ComparatorAction::MoveDown;
      }
      ImGui::EndDisabled();
      ImGui::SameLine();
      if(ui::icon_button(PLUDUX_ICON_COPY "##duplicate", "Duplicate")) {
        action = ComparatorAction::Duplicate;
      }
      ImGui::SameLine();
      if(ui::icon_button(PLUDUX_ICON_DELETE "##remove", "Remove")) {
        action = ComparatorAction::Remove;
      }

      ImGui::Separator();
      auto order = comparators[comparator_index].order();
      ui::field_label(
       "Order",
       "Higher first prioritizes larger finite scores; Lower first "
       "prioritizes smaller finite scores. Non-finite scores rank last.");
      const auto* order_label =
       order == backtest::PortfolioEntryComparatorOrder::HigherFirst
        ? "Higher first"
        : "Lower first";
      if(ImGui::BeginCombo("##comparator_order", order_label)) {
        if(ImGui::Selectable(
            "Higher first",
            order == backtest::PortfolioEntryComparatorOrder::HigherFirst)) {
          order = backtest::PortfolioEntryComparatorOrder::HigherFirst;
        }
        if(ImGui::Selectable(
            "Lower first",
            order == backtest::PortfolioEntryComparatorOrder::LowerFirst)) {
          order = backtest::PortfolioEntryComparatorOrder::LowerFirst;
        }
        ImGui::EndCombo();
      }
      comparators[comparator_index].order(order);

      ui::field_label("Expression");
      auto expression = comparators[comparator_index].expression();
      self.series_node_editor_.render(expression, context);
      comparators[comparator_index].expression(std::move(expression));

      ImGui::EndChild();
      ImGui::Spacing();

      auto advance = true;
      if(action == ComparatorAction::MoveUp) {
        std::swap(comparators[comparator_index],
                  comparators[comparator_index - 1]);
      } else if(action == ComparatorAction::MoveDown) {
        std::swap(comparators[comparator_index],
                  comparators[comparator_index + 1]);
      } else if(action == ComparatorAction::Duplicate) {
        comparators.insert(
         comparators.begin() +
          static_cast<std::ptrdiff_t>(comparator_index + 1),
         comparators[comparator_index]);
      } else if(action == ComparatorAction::Remove) {
        comparators.erase(comparators.begin() +
                          static_cast<std::ptrdiff_t>(comparator_index));
        advance = false;
      }
      ImGui::PopID();
      if(advance) {
        ++comparator_index;
      }
    }
    if(ImGui::Button(PLUDUX_ICON_ADD " Add comparator",
                     ImVec2{ImGui::GetContentRegionAvail().x, 0.0f})) {
      comparators.emplace_back();
    }

    ui::form_section(
      "Ordered Systems",
     "Order is the final deterministic tie-breaker when entries compare "
     "equally.");
     auto handles = portfolio.system_handles();
    const auto visible_rows = std::clamp<std::size_t>(handles.size(), 1, 6);
    const auto list_height =
     static_cast<float>(visible_rows) * ImGui::GetFrameHeightWithSpacing() +
     (2.0f * ImGui::GetStyle().WindowPadding.y);
    ImGui::BeginChild(
      "ordered_systems", ImVec2{0.0f, list_height}, ImGuiChildFlags_Borders);
    if(handles.empty()) {
       ImGui::TextDisabled("No systems selected.");
    }
    auto index = std::size_t{};
    while(index < handles.size()) {
       const auto handle = handles[index];
       const auto* system = app_state.get_system_if_present(handle);
       ImGui::PushID(static_cast<int>(index));
       const auto action = self.ordered_backtest_row(
         system ? system->name().c_str() : "Missing System",
         !system,
       index,
       handles.size());
      if(action == ui::ResourceRowAction::MoveUp) {
        std::swap(handles[index], handles[index - 1]);
      } else if(action == ui::ResourceRowAction::MoveDown) {
        std::swap(handles[index], handles[index + 1]);
      } else if(action == ui::ResourceRowAction::Delete) {
        handles.erase(handles.begin() + static_cast<std::ptrdiff_t>(index));
        ImGui::PopID();
        continue;
      }
      ImGui::PopID();
      ++index;
    }
    ImGui::EndChild();

    self.strategy_picker(app_state, handles);
     portfolio.system_handles(std::move(handles));

    if(!app_state.is_portfolio_ready(portfolio)) {
      ImGui::Spacing();
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
                             ImGui::GetContentRegionAvail().x);
      ImGui::TextDisabled(
       PLUDUX_ICON_WARNING
       " This Portfolio can be saved, but it cannot run until a Market, "
         "Broker, and at least one complete System is configured.");
      ImGui::PopTextWrapPos();
    }

    ImGui::EndChild();

    if(self.editing_handle_) {
      const auto* stored =
       app_state.get_portfolio_if_present(*self.editing_handle_);
      const auto changed = stored && !self.same_portfolio(*stored, portfolio);
      if(ImGui::Button("OK")) {
        if(changed) {
          self.submit_changes(context, true);
        } else {
          self.discard_draft();
        }
      }
      ImGui::SameLine();
      if(ImGui::Button("Cancel")) {
        self.editor_open_ = false;
      }
      ImGui::SameLine();
      const auto draft_action = ui::apply_reset_button(changed);
      if(draft_action == ui::DraftAction::Apply) {
        self.submit_changes(context, false);
      } else if(draft_action == ui::DraftAction::Reset && stored) {
        self.editing_ = self.make_editable_portfolio(*stored);
      }
    } else {
      if(ImGui::Button("Create Portfolio")) {
        self.submit_changes(context, true);
      }
      ImGui::SameLine();
      if(ImGui::Button("Cancel")) {
        self.discard_draft();
      }
    }
    ImGui::EndGroup();
  }

  void submit_changes(this PortfoliosWindow& self,
                      WindowContext& context,
                      bool close_editor)
  {
    const auto handle = self.editing_handle_;
    if(!context.prepare_resource_name<backtest::PortfolioStoreHandle>(
        *self.editing_, handle)) {
      return;
    }
    const auto value = *self.editing_;
    context.push_edit(handle ? "Edit Portfolio" : "Add Portfolio",
                      [handle, value](ApplicationState& state) {
                        if(handle) {
                          state.update_portfolio(*handle, value);
                          state.select_portfolio(*handle);
                        } else if(const auto created =
                                   state.add_portfolio(value)) {
                          state.select_portfolio(*created);
                        }
                      });
    if(close_editor) {
      self.discard_draft();
    }
  }

  static auto same_portfolio(const backtest::Portfolio& lhs,
                             const backtest::Portfolio& rhs) noexcept -> bool
  {
    return lhs.name() == rhs.name() && lhs.equivalent_rules(rhs);
  }

  static auto ordered_backtest_row(const char* name,
                                   bool missing,
                                   std::size_t index,
                                   std::size_t count) -> ui::ResourceRowAction
  {
    const auto row_start = ImGui::GetCursorScreenPos();
    const auto row_width = ImGui::GetContentRegionAvail().x;
    const auto row_height = ImGui::GetFrameHeight();
    ImGui::SetNextItemAllowOverlap();
    ImGui::Selectable("##ordered_backtest_row",
                      false,
                      ImGuiSelectableFlags_AllowOverlap,
                      ImVec2{row_width, row_height});

    const auto& style = ImGui::GetStyle();
    const auto button_width =
     ImGui::CalcTextSize(PLUDUX_ICON_MOVE_UP).x + (2.0f * style.FramePadding.x);
    const auto buttons_width =
     (3.0f * button_width) + (2.0f * style.ItemSpacing.x);
    const auto buttons_start_x =
     std::max(row_start.x, row_start.x + row_width - buttons_width);

    ImGui::SetCursorScreenPos(row_start);
    ImGui::AlignTextToFramePadding();
    if(missing) {
      ImGui::TextDisabled("%s", name);
    } else {
      ImGui::TextUnformatted(name);
    }

    auto action = ui::ResourceRowAction::None;
    ImGui::SetCursorScreenPos(ImVec2{buttons_start_x, row_start.y});
    ImGui::BeginDisabled(index == 0);
    if(ui::icon_button(PLUDUX_ICON_MOVE_UP "##move_up", "Move up")) {
      action = ui::ResourceRowAction::MoveUp;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(index + 1 == count);
    if(ui::icon_button(PLUDUX_ICON_MOVE_DOWN "##move_down", "Move down")) {
      action = ui::ResourceRowAction::MoveDown;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(ui::icon_button(PLUDUX_ICON_DELETE "##remove", "Remove")) {
      action = ui::ResourceRowAction::Delete;
    }
    ImGui::Separator();
    return action;
  }

  void strategy_picker(this PortfoliosWindow& self,
                       const ApplicationState& app_state,
                        std::vector<backtest::SystemStoreHandle>& selected)
  {
    const auto button_width = ImGui::GetContentRegionAvail().x;
     if(ImGui::Button(PLUDUX_ICON_ADD " Add Systems...",
                     ImVec2{button_width, 0.0f})) {
       self.strategy_picker_filter_.Clear();
       ImGui::OpenPopup("add_systems");
    }

     if(!ImGui::BeginPopup("add_systems")) {
      return;
    }

     ImGui::TextUnformatted("Add Systems");
     ImGui::TextDisabled("Choose any number of systems in priority order.");
    ui::search_filter(self.strategy_picker_filter_,
                       "##portfolio_strategy_search");

      const auto& available = app_state.get_system_handles();
    auto addable_count = std::size_t{};
    for(const auto handle : available) {
       const auto* system = app_state.get_system_if_present(handle);
       if(system &&
           self.strategy_picker_filter_.PassFilter(system->name().c_str()) &&
         std::ranges::find(selected, handle) == selected.end()) {
        ++addable_count;
      }
    }

    ImGui::BeginDisabled(addable_count == 0);
    if(ImGui::Button("Add all matches")) {
      for(const auto handle : available) {
         const auto* system = app_state.get_system_if_present(handle);
         if(system &&
             self.strategy_picker_filter_.PassFilter(system->name().c_str()) &&
           std::ranges::find(selected, handle) == selected.end()) {
          selected.push_back(handle);
        }
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(ImGui::Button("Done")) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::Separator();

    if(addable_count == 0) {
       ImGui::TextDisabled("No matching Systems available.");
    }
    for(const auto handle : available) {
       const auto* system = app_state.get_system_if_present(handle);
       if(!system ||
           !self.strategy_picker_filter_.PassFilter(system->name().c_str()) ||
         std::ranges::find(selected, handle) != selected.end()) {
        continue;
      }
      ImGui::PushID(static_cast<int>(handle.slot_index()));
      ImGui::PushID(static_cast<int>(handle.generation()));
       if(ImGui::Selectable(system->name().c_str(),
                           false,
                           ImGuiSelectableFlags_NoAutoClosePopups)) {
        selected.push_back(handle);
      }
      ImGui::PopID();
      ImGui::PopID();
    }
    ImGui::EndPopup();
  }

  static void intrabar_path_combo(backtest::Portfolio& portfolio)
  {
    using backtest::IntrabarPath;
    using Choice = std::pair<IntrabarPath, const char*>;
    constexpr auto choices =
     std::array{Choice{IntrabarPath::LowFirst, "Low First"},
                Choice{IntrabarPath::HighFirst, "High First"},
                Choice{IntrabarPath::CandleDirection, "Candle Direction"}};
    const auto path = portfolio.intrabar_path();
    const auto current = std::ranges::find(choices, path, &Choice::first);
    ui::field_label("Intrabar Path");
    if(ImGui::BeginCombo("##portfolio_intrabar_path",
                         current == choices.end() ? "" : current->second)) {
      for(const auto& [value, label] : choices) {
        const auto selected = value == path;
        if(ImGui::Selectable(label, selected)) {
          portfolio.intrabar_path(value);
        }
        if(selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }

  static void market_combo(const ApplicationState& app_state,
                           backtest::Portfolio& portfolio)
  {
    const auto* current =
     app_state.get_market_if_present(portfolio.market_handle());
    ui::field_label("Market");
    if(ImGui::BeginCombo("##portfolio_market",
                         current ? current->name().c_str() : "Select market")) {
      for(const auto handle : app_state.get_market_handles()) {
        const auto& market = app_state.get_market(handle);
        if(ImGui::Selectable(market.name().c_str(),
                             handle == portfolio.market_handle())) {
          portfolio.market_handle(handle);
        }
      }
      ImGui::EndCombo();
    }
  }

  static void broker_combo(const ApplicationState& app_state,
                           backtest::Portfolio& portfolio)
  {
    const auto* current =
     app_state.get_broker_if_present(portfolio.broker_handle());
    ui::field_label("Broker");
    if(ImGui::BeginCombo("##portfolio_broker",
                         current ? current->name().c_str() : "Select broker")) {
      for(const auto handle : app_state.get_broker_handles()) {
        const auto& broker = app_state.get_broker(handle);
        if(ImGui::Selectable(broker.name().c_str(),
                             handle == portfolio.broker_handle())) {
          portfolio.broker_handle(handle);
        }
      }
      ImGui::EndCombo();
    }
  }
};

} // namespace pludux::apps
