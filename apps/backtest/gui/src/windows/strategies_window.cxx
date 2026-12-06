module;
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#ifdef __EMSCRIPTEN__
#include "../emscripten_js_imports.hpp"
#else
#include <nfd.hpp>
#endif

#include "../ui/pludux_icons.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

export module pludux.apps.backtest:windows.strategies_window;

import pludux.backtest;
import :built_in_strategies;
import :window_context;
import :ui.widgets;
import :ui.node_editor;

namespace pludux::apps {

using pludux::backtest::ErasedPlotMethod;
using pludux::backtest::ErasedPlotMethodContext;
using pludux::backtest::ErasedPlotSourceMethod;
using pludux::backtest::HLinePlotMethod;
using LinePlotMethod = pludux::backtest::LinePlotMethod<
 ErasedPlotSourceMethod<ErasedPlotMethodContext>>;
using HistogramPlotMethod = pludux::backtest::HistogramPlotMethod<
 ErasedPlotSourceMethod<ErasedPlotMethodContext>>;
using MomentumHistogramPlotMethod =
 pludux::backtest::MomentumHistogramPlotMethod<
  ErasedPlotSourceMethod<ErasedPlotMethodContext>>;
using pludux::backtest::ConstantPlotSourceMethod;
using pludux::backtest::SeriesPlotSourceMethod;
auto get_plot_method_id(const ErasedPlotMethod<ErasedPlotMethodContext>& method)
 -> std::string
{
  if(plot_method_cast<HLinePlotMethod>(method)) {
    return "PLOT.HLINE";
  }

  if(plot_method_cast<LinePlotMethod>(method)) {
    return "PLOT.LINE";
  }

  if(plot_method_cast<HistogramPlotMethod>(method)) {
    return "PLOT.HISTOGRAM";
  }

  if(plot_method_cast<MomentumHistogramPlotMethod>(method)) {
    return "PLOT.MOMENTUM_HISTOGRAM";
  }

  return "UNKNOWN";
}

auto get_plot_method_title(const std::string& plot_id) -> std::string
{
  if(plot_id == "PLOT.LINE") {
    return "Line";
  } else if(plot_id == "PLOT.HLINE") {
    return "Horizontal Line";
  } else if(plot_id == "PLOT.HISTOGRAM") {
    return "Histogram";
  } else if(plot_id == "PLOT.MOMENTUM_HISTOGRAM") {
    return "Momentum Histogram";
  }

  return "Unknown";
}

auto get_default_plot_method(const std::string& plot_id)
 -> ErasedPlotMethod<ErasedPlotMethodContext>
{
  if(plot_id == "PLOT.LINE") {
    return LinePlotMethod{ConstantPlotSourceMethod{0.0}, 0xFFFFFFFF};
  }

  if(plot_id == "PLOT.HLINE") {
    return HLinePlotMethod{0.0, 0xFFFFFFFF};
  }

  if(plot_id == "PLOT.HISTOGRAM") {
    return HistogramPlotMethod{ConstantPlotSourceMethod{0.0}};
  }

  if(plot_id == "PLOT.MOMENTUM_HISTOGRAM") {
    return MomentumHistogramPlotMethod{ConstantPlotSourceMethod{0.0}};
  }

  throw std::invalid_argument{
   std::format("Unknown plot method id: {}", plot_id)};
}

auto get_plot_source_method_id(
 const ErasedPlotSourceMethod<ErasedPlotMethodContext>& method) -> std::string
{
  if(plot_source_method_cast<ConstantPlotSourceMethod>(method)) {
    return "PLOT_SOURCE.CONSTANT";
  } else if(plot_source_method_cast<SeriesPlotSourceMethod>(method)) {
    return "PLOT_SOURCE.SERIES";
  }

  return "UNKNOWN";
}

auto get_plot_source_method_title(const std::string& plot_source_id)
 -> std::string
{
  if(plot_source_id == "PLOT_SOURCE.CONSTANT") {
    return "Constant Value";
  }

  if(plot_source_id == "PLOT_SOURCE.SERIES") {
    return "Series";
  }

  return "Unknown";
}

auto get_default_plot_source_method(const std::string& plot_source_id)
 -> ErasedPlotSourceMethod<ErasedPlotMethodContext>
{
  if(plot_source_id == "PLOT_SOURCE.CONSTANT") {
    return ConstantPlotSourceMethod{0.0};
  }

  if(plot_source_id == "PLOT_SOURCE.SERIES") {
    return SeriesPlotSourceMethod{""};
  }

  throw std::invalid_argument{
   std::format("Unknown plot source method id: {}", plot_source_id)};
}

export class StrategiesWindow {
public:
  StrategiesWindow()
  {
  }

  void render(this auto& self, WindowContext& context)
  {
    ImGui::Begin("Strategies");

    switch(self.current_page_) {
    case Page::BuiltIn:
      self.render_built_in_strategies(context);
      break;
    case Page::AddNew:
      self.render_add_new_strategy(context);
      break;
    case Page::Edit:
      self.render_edit_strategy(context);
      break;
    case Page::List:
    default:
      self.render_list_strategies(context);
      break;
    }

    ImGui::End();
  }

  void discard_draft(this StrategiesWindow& self)
  {
    self.reset();
  }

private:
  enum class Page { List, BuiltIn, AddNew, Edit } current_page_{Page::List};

  std::optional<backtest::StrategyStoreHandle> selected_strategy_handle_opt_;
  std::shared_ptr<backtest::Strategy> editing_strategy_ptr_;
  std::shared_ptr<backtest::Strategy> editor_baseline_ptr_;

  ImGuiTextFilter strategy_filter_;
  ImGuiTextFilter built_in_strategy_filter_;

  std::vector<std::string> available_series_names_;
  std::unordered_map<std::string, std::string> changed_series_names_;


  auto render_node(this const StrategiesWindow& self,
                   backtest::StrategyNode& node,
                   WindowContext& context,
                   ui::NodeField field = ui::NodeField::Series) -> bool
  {
    return ui::render_node(
     node, self.available_series_names_, self.changed_series_names_, field,
     [&](std::string message) { context.alert(std::move(message)); });
  }

  auto has_unsaved_changes(this const auto& self) -> bool
  {
    return self.editing_strategy_ptr_ && self.editor_baseline_ptr_ &&
           *self.editing_strategy_ptr_ != *self.editor_baseline_ptr_;
  }

  void begin_add_strategy(this auto& self)
  {
    self.current_page_ = Page::AddNew;
    self.selected_strategy_handle_opt_ = std::nullopt;
    self.editing_strategy_ptr_ = std::make_shared<backtest::Strategy>();
    self.editor_baseline_ptr_ =
     std::make_shared<backtest::Strategy>(*self.editing_strategy_ptr_);
  }

  void begin_add_strategy(this auto& self, backtest::Strategy strategy)
  {
    self.current_page_ = Page::AddNew;
    self.selected_strategy_handle_opt_ = std::nullopt;
    self.editing_strategy_ptr_ =
     std::make_shared<backtest::Strategy>(std::move(strategy));
    self.editor_baseline_ptr_ =
     std::make_shared<backtest::Strategy>(*self.editing_strategy_ptr_);
  }

  void begin_edit_strategy(this auto& self,
                        backtest::StrategyStoreHandle strategy_handle,
                        const backtest::Strategy& strategy)
  {
    self.current_page_ = Page::Edit;
    if(self.selected_strategy_handle_opt_ != strategy_handle ||
       !self.editing_strategy_ptr_ || !self.editor_baseline_ptr_) {
      self.selected_strategy_handle_opt_ = strategy_handle;
      self.editing_strategy_ptr_ = std::make_shared<backtest::Strategy>(strategy);
      self.editor_baseline_ptr_ = std::make_shared<backtest::Strategy>(strategy);
    }
  }

  void request_leave_editor(this auto& self)
  {
    self.current_page_ = Page::List;
  }

  void export_strategy(this const auto&,
                    const backtest::Strategy& strategy,
                    WindowContext& context)
  {
    const auto serialized_strategy = stringify_strategy(strategy);
#ifdef __EMSCRIPTEN__
    const auto file_name = "pludux-strategy-" + strategy.name() + ".json";
    pludux_js_save_file(
     file_name.c_str(), serialized_strategy.c_str(), "application/json");
#else
    auto nfd_guard = NFD::Guard{};
    auto out_path = NFD::UniquePath{};
    const auto filter_item =
     std::array<nfdfilteritem_t, 1>{{"JSON Files", "json"}};
    const auto result =
     NFD::SaveDialog(out_path, filter_item.data(), filter_item.size());

    if(result == NFD_OKAY) {
      const auto saved_path = std::string(out_path.get());
      auto out_stream = std::ofstream{saved_path};
      if(!out_stream.is_open()) {
        throw std::runtime_error(
         std::format("Failed to open '{}' for writing.", saved_path));
      }
      out_stream << serialized_strategy;
    } else if(result == NFD_ERROR) {
      throw std::runtime_error(
       std::format("Error '{}': {}", "Export", NFD::GetError()));
    }
#endif
  }

  void import_strategies(this const auto&, WindowContext& context)
  {
#ifdef __EMSCRIPTEN__
    using JsOnOpenedFileContentReady =
     std::function<void(const std::string&, const std::string&, void*)>;

    static const auto callback =
     JsOnOpenedFileContentReady{[](const std::string& file_name,
                                   const std::string& file_data,
                                   void* user_data) {
       auto& callback_context = *reinterpret_cast<WindowContext*>(user_data);
       callback_context.push_edit("Import Strategy",
                                  LoadStrategyJsonAction{file_name, file_data});
     }};
    pludux_js_open_multiple_text_files(".json", &callback, &context);
#else
    auto nfd_guard = NFD::Guard{};
    auto in_paths = NFD::UniquePathSet{};
    const auto filter_item =
     std::array<nfdfilteritem_t, 1>{{"JSON Files", "json"}};
    auto result =
     NFD::OpenDialogMultiple(in_paths, filter_item.data(), filter_item.size());

    try {
      if(result == NFD_OKAY) {
        auto paths_count = nfdpathsetsize_t{};
        result = NFD::PathSet::Count(in_paths, paths_count);
        if(result == NFD_ERROR) {
          throw std::runtime_error(
           std::format("Error '{}': {}", "Import", NFD::GetError()));
        }

        for(nfdpathsetsize_t i = 0; i < paths_count; ++i) {
          auto in_path = NFD::UniquePathSetPath{};
          result = NFD::PathSet::GetPath(in_paths, i, in_path);
          if(result == NFD_ERROR) {
            throw std::runtime_error(
             std::format("Error '{}': {}", "Import", NFD::GetError()));
          }
          context.push_edit("Import Strategy",
                            LoadStrategyJsonAction{std::string{in_path.get()}});
        }
      } else if(result == NFD_ERROR) {
        throw std::runtime_error(
         std::format("Error '{}': {}", "Import", NFD::GetError()));
      }
    } catch(const std::exception& ex) {
      context.alert(ex.what());
    }
#endif
  }

  void render_list_strategies(this auto& self, WindowContext& context)
  {
    const auto& app_state = context.app_state();
    const auto& strategy_handles = app_state.get_strategy_handles();
    const auto duplicates =
     app_state.duplicate_resource_names<backtest::StrategyStoreHandle>();

    ImGui::BeginGroup();
    if(ImGui::Button(PLUDUX_ICON_ADD " New Strategy")) {
      self.begin_add_strategy();
    }
    ImGui::SameLine();
    if(ImGui::Button(PLUDUX_ICON_IMPORT " Import")) {
      self.import_strategies(context);
    }
    ImGui::SameLine();
    if(ImGui::Button("Built-in Strategies")) {
      self.current_page_ = Page::BuiltIn;
    }
    ImGui::Spacing();
    ui::search_filter(self.strategy_filter_, "##strategy_search");
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
      ImGui::SetTooltip("Filter strategies by name");
    }
    ImGui::Separator();

    const auto visible_strategy_count =
     std::ranges::count_if(strategy_handles, [&](const auto strategy_handle) {
       return self.strategy_filter_.PassFilter(
        app_state.get_strategy(strategy_handle).name().c_str());
     });

    ImGui::BeginChild("strategy_list", ImVec2(0, 0));
    if(strategy_handles.empty()) {
      ImGui::Spacing();
      ImGui::TextDisabled("No strategies yet.");
      ImGui::TextWrapped(
       "Create a strategy or import one from a Pludux strategy JSON file.");
    } else if(visible_strategy_count == 0) {
      ImGui::Spacing();
      ImGui::TextDisabled("No strategies match this search.");
    }

    for(std::size_t i = 0; i < strategy_handles.size(); ++i) {
      const auto strategy_handle = strategy_handles[i];
      const auto& strategy = app_state.get_strategy(strategy_handle);
      const auto& strategy_name = strategy.name();

      if(!self.strategy_filter_.PassFilter(strategy_name.c_str())) {
        continue;
      }

      ImGui::PushID(i);

      ImGui::SetNextItemAllowOverlap();
      const auto is_selected = app_state.selected_strategy_handle() == strategy_handle;
      const auto has_draft = self.selected_strategy_handle_opt_ == strategy_handle &&
                             self.has_unsaved_changes();
      auto display_name =
       WindowContext::resource_label(strategy_name, duplicates);
      if(has_draft) {
        display_name += " (Unsaved)";
      }
      const auto row_start = ImGui::GetCursorScreenPos();
      const auto row_width = ImGui::GetContentRegionAvail().x;
      const auto row_height = ImGui::GetFrameHeight();

      const auto row_clicked =
       ImGui::Selectable("##strategy_row",
                         is_selected,
                         ImGuiSelectableFlags_AllowDoubleClick |
                          ImGuiSelectableFlags_AllowOverlap,
                         ImVec2(row_width, row_height));
      if(row_clicked) {
        context.push_view_action([strategy_handle](ApplicationState& state) {
          state.select_strategy(strategy_handle);
        });
      }
      if(row_clicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        self.begin_edit_strategy(strategy_handle, strategy);
      }

      ImGui::SetCursorScreenPos(row_start);
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(display_name.c_str());

      const auto& style = ImGui::GetStyle();
      const auto spacing = style.ItemSpacing.x;
      const auto edit_width =
       ImGui::CalcTextSize(PLUDUX_ICON_EDIT).x + (2.0f * style.FramePadding.x);
      const auto more_width =
       ImGui::CalcTextSize(PLUDUX_ICON_MORE).x + (2.0f * style.FramePadding.x);
      const auto buttons_width = edit_width + spacing + more_width;
      const auto buttons_start_x =
       std::max(row_start.x, row_start.x + row_width - buttons_width);

      ImGui::SetCursorScreenPos(ImVec2(buttons_start_x, row_start.y));

      if(ui::icon_button(PLUDUX_ICON_EDIT "##edit_strategy", "Edit strategy")) {
        self.begin_edit_strategy(strategy_handle, strategy);
      }
      ImGui::SameLine();
      if(ui::icon_button(PLUDUX_ICON_MORE "##strategy_menu", "More actions")) {
        ImGui::OpenPopup("strategy_menu_more");
      }

      if(ImGui::BeginPopup("strategy_menu_more")) {
        if(ImGui::MenuItem(PLUDUX_ICON_EDIT " Edit")) {
          self.begin_edit_strategy(strategy_handle, strategy);
        }
        if(ImGui::MenuItem(PLUDUX_ICON_COPY " Duplicate")) {
          context.push_edit(
           "Duplicate Strategy", [strategy_handle](ApplicationState& app_state) {
             const auto& strategy = app_state.get_strategy(strategy_handle);
             auto duplicate_strategy = strategy;
             duplicate_strategy.name(
              app_state.copy_resource_name<backtest::StrategyStoreHandle>(
               strategy.name()));
             app_state.add_strategy(std::move(duplicate_strategy));
           });
        }
        if(ImGui::MenuItem(PLUDUX_ICON_EXPORT " Export")) {
          self.export_strategy(strategy, context);
        }
        ImGui::Separator();

        const auto move_up_disabled = i == 0;
        if(ImGui::MenuItem(PLUDUX_ICON_MOVE_UP " Move Up",
                           nullptr,
                           false,
                           !move_up_disabled)) {
          context.push_edit(
           "Move Strategy Up",
           [from_index = i, to_index = i - 1](ApplicationState& app_state) {
             app_state.reorder_list_strategy(from_index, to_index);
           });
        }

        const auto move_down_disabled = i == strategy_handles.size() - 1;
        if(ImGui::MenuItem(PLUDUX_ICON_MOVE_DOWN " Move Down",
                           nullptr,
                           false,
                           !move_down_disabled)) {
          context.push_edit(
           "Move Strategy Down",
           [from_index = i, to_index = i + 1](ApplicationState& app_state) {
             app_state.reorder_list_strategy(from_index, to_index);
           });
        }
        ImGui::Separator();
        if(ImGui::MenuItem(PLUDUX_ICON_DELETE " Delete")) {
          context.push_edit("Delete Strategy",
                            [strategy_handle](ApplicationState& app_state) {
                              app_state.remove_strategy(strategy_handle);
                            });
        }

        ImGui::EndPopup();
      }

      ImGui::PopID();
      ImGui::Separator();
    }

    ImGui::EndChild();
    ImGui::EndGroup();
  }

  void render_built_in_strategies(this auto& self, WindowContext& context)
  {
    ImGui::BeginGroup();
    if(ui::icon_button(PLUDUX_ICON_BACK "##back_to_strategies",
                       "Back to strategies")) {
      self.current_page_ = Page::List;
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Built-in Strategies");
    ImGui::Separator();

    ui::search_filter(self.built_in_strategy_filter_,
                      "##built_in_strategy_search");
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
      ImGui::SetTooltip("Filter built-in strategies by name or description");
    }
    ImGui::Separator();

    const auto strategies = built_in_strategies();
    const auto visible_strategy_count =
     std::ranges::count_if(strategies, [&](const auto& strategy) {
       const auto searchable_text =
        std::format("{}\n{}", strategy.name, strategy.description);
       return self.built_in_strategy_filter_.PassFilter(
        searchable_text.c_str());
     });

    ImGui::BeginChild("built_in_strategy_list", ImVec2(0, 0));
    if(visible_strategy_count == 0) {
      ImGui::Spacing();
      ImGui::TextDisabled("No built-in strategies match this search.");
    }

    for(const auto& strategy : strategies) {
      const auto searchable_text =
       std::format("{}\n{}", strategy.name, strategy.description);
      if(!self.built_in_strategy_filter_.PassFilter(searchable_text.c_str())) {
        continue;
      }

      ImGui::PushID(strategy.name.data());
      ImGui::TextUnformatted(strategy.name.data(),
                             strategy.name.data() + strategy.name.size());
      ImGui::TextDisabled("%.*s",
                          static_cast<int>(strategy.description.size()),
                          strategy.description.data());
      if(ImGui::Button("Use Strategy")) {
        try {
          self.begin_add_strategy(
           backtest::parse_strategy(strategy.name, std::string{strategy.json}));
        } catch(const std::exception& ex) {
          context.alert(std::format("Failed to load built-in strategy '{}':\n{}",
                                    strategy.name,
                                    ex.what()));
        }
      }
      ImGui::Separator();
      ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::EndGroup();
  }

  void render_add_new_strategy(this auto& self, WindowContext& context)
  {
    ImGui::BeginGroup();
    if(ui::icon_button(PLUDUX_ICON_BACK "##back_to_strategies",
                       "Back to strategies")) {
      self.reset();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("New Strategy");
    if(self.has_unsaved_changes()) {
      ImGui::SameLine();
      ImGui::TextDisabled("(Unsaved)");
    }
    ImGui::Separator();

    ImGui::BeginChild("add_strategy_content",
                      ImVec2(0, -ImGui::GetFrameHeightWithSpacing()));
    self.edit_strategy_form(context);
    ImGui::EndChild();

    if(ImGui::Button(PLUDUX_ICON_ADD " Create")) {
      if(self.submit_strategy_changes(context)) {
        self.reset();
      }
    }

    ImGui::SameLine();
    if(ImGui::Button("Cancel")) {
      self.reset();
    }

    ImGui::EndGroup();
  }

  void render_edit_strategy(this auto& self, WindowContext& context)
  {
    ImGui::BeginGroup();
    if(ui::icon_button(PLUDUX_ICON_BACK "##back_to_strategies",
                       "Back to strategies")) {
      self.request_leave_editor();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Edit Strategy");
    if(self.has_unsaved_changes()) {
      ImGui::SameLine();
      ImGui::TextDisabled("(Unsaved)");
    }
    ImGui::Separator();

    ImGui::BeginChild("edit_strategy_content",
                      ImVec2(0, -ImGui::GetFrameHeightWithSpacing()));
    self.edit_strategy_form(context);
    ImGui::EndChild();

    const auto changed = self.has_unsaved_changes();
    if(ImGui::Button("OK")) {
      if(!changed || self.submit_strategy_changes(context)) {
        self.reset();
      }
    }

    ImGui::SameLine();
    if(ImGui::Button("Cancel")) {
      self.request_leave_editor();
    }

    ImGui::SameLine();
    const auto draft_action = ui::apply_reset_button(changed);
    if(draft_action == ui::DraftAction::Apply) {
      if(self.submit_strategy_changes(context)) {
        self.editor_baseline_ptr_ =
         std::make_shared<backtest::Strategy>(*self.editing_strategy_ptr_);
      }
    } else if(draft_action == ui::DraftAction::Reset) {
      const auto strategy_handle = self.selected_strategy_handle_opt_.value();
      const auto& strategy = context.app_state().get_strategy(strategy_handle);
      self.editing_strategy_ptr_ = std::make_shared<backtest::Strategy>(strategy);
      self.editor_baseline_ptr_ = std::make_shared<backtest::Strategy>(strategy);
    }

    ImGui::EndGroup();
  }

  void edit_strategy_form(this auto& self, WindowContext& context)
  {
    ui::form_section(
     "Strategy Details",
     "Build reusable trading rules from series, entry and exit conditions, "
     "and optional chart plots. A blank name is saved as 'Unnamed'.");
    {
      ui::field_label("Name");
      auto strategy_name = self.editing_strategy_ptr_->name();
      ImGui::InputTextWithHint("##strategy_name", "Unnamed", &strategy_name);
      self.editing_strategy_ptr_->name(strategy_name);
      ImGui::Spacing();
    }

    {
      auto& series_nodes = self.editing_strategy_ptr_->series_nodes();
      const auto header = std::format(
       "Series Nodes ({})###series_nodes_section", series_nodes.size());

      self.changed_series_names_.clear();
      self.available_series_names_.clear();

      if(!ui::collapsible_section(header.c_str())) {
        // Collapsed: still populate available_series_names_ so other
        // sections (Plots, Positions) can reference existing series.
        for(auto& [series_name, series_node] : series_nodes) {
          self.available_series_names_.push_back(series_name);
        }
      } else {
        ui::section_description(
         "Create named calculations that can be reused by position rules and "
         "plots. Names must be unique within this strategy.");
        auto updated_series_nodes = series_nodes;
        for(auto id_counter = 0;
            auto& [series_name, series_node] : series_nodes) {
          ImGui::PushID(id_counter++);

          ui::field_label("Name");
          auto updated_series_name = series_name;
          ImGui::InputTextWithHint(
           "##series_name", "Unique series name", &updated_series_name);
          if(ImGui::IsItemDeactivatedAfterEdit()) {
            if(updated_series_name != series_name) {
              self.changed_series_names_[series_name] = updated_series_name;
            }
          }

          ui::field_label("Node");
          ImGui::PushID("series_node");
          self.render_node(series_node, context);
          ImGui::PopID();
          updated_series_nodes.set(series_name, series_node);

          if(ui::right_aligned_button(PLUDUX_ICON_DELETE " Delete")) {
            updated_series_nodes.remove(series_name);
            self.changed_series_names_.erase(series_name);
          } else {
            self.available_series_names_.push_back(series_name);
          }

          ImGui::Separator();
          ImGui::PopID();
        }

        for(auto& [old_name, new_name] : self.changed_series_names_) {
          if(updated_series_nodes.rename(old_name, new_name)) {
            auto it = std::ranges::find(self.available_series_names_, old_name);
            if(it != self.available_series_names_.end()) {
              *it = new_name;
            }
          } else {
            const auto error_message = std::format(
             "Failed to rename series '{}' to '{}'.", old_name, new_name);
            context.alert(error_message);
          }
        }

        series_nodes = std::move(updated_series_nodes);

        if(ImGui::Button(PLUDUX_ICON_ADD " Add Series")) {
          auto new_series_name =
           std::format("new_var_{}", series_nodes.size() + 1);
          auto new_series_node = backtest::StrategyNode{CloseNode{}};
          series_nodes.set(new_series_name, new_series_node);
        }
      }

      ImGui::Text("");
    }

    if(ui::collapsible_section("Positions")) {
      ui::section_description(
       "Configure long and short entry rules independently. Exit, stop-loss, "
       "take-profit, pyramiding, and risk controls are optional.");
      if(ui::collapsible_section("Long Position###long_position_section",
                                 false)) {
        ImGui::PushID("long_position");
        ImGui::Indent();

        auto long_position = self.editing_strategy_ptr_->long_position();
        self.render_position_form(long_position, context);
        self.editing_strategy_ptr_->long_position(std::move(long_position));

        ImGui::Unindent();
        ImGui::PopID();
      }

      if(ui::collapsible_section("Short Position###short_position_section",
                                 false)) {
        ImGui::PushID("short_position");
        ImGui::Indent();

        auto short_position = self.editing_strategy_ptr_->short_position();
        self.render_position_form(short_position, context);
        self.editing_strategy_ptr_->short_position(std::move(short_position));

        ImGui::Unindent();
        ImGui::PopID();
      }
    }

    ImGui::Text("");

    {
      auto plot_groups = self.editing_strategy_ptr_->plots();
      const auto header =
       std::format("Plots ({})###plots_section", plot_groups.size());

      if(ui::collapsible_section(header.c_str())) {
        ui::section_description(
         "Add reference lines or calculated series to the chart. Overlay "
         "plots share the price panel; other plots use a separate panel.");
        for(auto i = 0; i < plot_groups.size(); ++i) {
          auto& plot_group = plot_groups[i];

          ImGui::PushID(i);

          ui::field_label("Plot Name");
          auto plot_name = plot_group.name();
          ImGui::InputTextWithHint(
           "##plot_name", "Plot group name", &plot_name);
          plot_group.name(plot_name);

          ui::field_label("Overlays");
          auto overlay_enabled = plot_group.is_overlay();
          ImGui::Checkbox("##overlay_enabled", &overlay_enabled);
          plot_group.is_overlay(overlay_enabled);

          ImGui::Separator();

          {
            auto plot_items = plot_group.items();
            for(auto j = 0; j < plot_items.size(); ++j) {
              auto& plot_method = plot_items[j];
              ImGui::PushID(j);

              self.render_plot_method(plot_method, context);

              if(ui::right_aligned_button(PLUDUX_ICON_DELETE " Remove Item")) {
                plot_items.erase(plot_items.begin() + j);
                --j; // Adjust index after removal
              }

              ImGui::Separator();
              ImGui::PopID();
            }

            if(ImGui::Button(PLUDUX_ICON_ADD " Add Item")) {
              plot_items.emplace_back(get_default_plot_method("PLOT.HLINE"));
            }

            plot_group.items(plot_items);
          }

          if(ui::right_aligned_button(PLUDUX_ICON_DELETE " Remove Plot")) {
            plot_groups.erase(plot_groups.begin() + i);
            --i; // Adjust index after removal
          }

          ImGui::Separator();
          ImGui::PopID();
        }

        if(ImGui::Button(PLUDUX_ICON_ADD " Add Plot")) {
          plot_groups.emplace_back("New Plot");
        }
      }

      self.editing_strategy_ptr_->plots(std::move(plot_groups));
    }
  }

  void render_signal_order(this auto& self,
                           backtest::Strategy::SignalOrder& order,
                           WindowContext& context)
  {
    ui::field_label("Price");
    auto price = order.price();
    ImGui::PushID("price");
    self.render_node(price, context);
    ImGui::PopID();
    order.price(std::move(price));
    auto lookback = order.asset_lookback();
    ui::field_label(
     "Asset Lookback",
     "Number of real candles to look back for Asset data in the signal.");
    if(ui::input_uint32("##asset_lookback", lookback))
      order.asset_lookback(lookback);
  }

  auto render_exit_activation(this const auto&,
                              const char* id,
                              backtest::ExitActivation activation)
   -> backtest::ExitActivation
  {
    ui::field_label(
     "Activation",
     "Simultaneous evaluates every rule together. After Previous activates "
     "each rule only after the prior one has completed.");
    const auto preview = activation == backtest::ExitActivation::Simultaneous
                          ? "Simultaneous"
                          : "After Previous";
    if(ImGui::BeginCombo(id, preview)) {
      for(const auto [value, title] :
          {std::pair{backtest::ExitActivation::Simultaneous, "Simultaneous"},
           std::pair{backtest::ExitActivation::AfterPrevious,
                     "After Previous"}}) {
        const auto selected = activation == value;
        if(ImGui::Selectable(title, selected)) {
          activation = value;
        }
        if(selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    return activation;
  }

  auto render_pyramiding_retrigger(this const auto&,
                                   backtest::PyramidingRetrigger retrigger)
   -> backtest::PyramidingRetrigger
  {
    ui::field_label(
     "Retrigger",
     "Every Evaluation can add another layer while the signal remains true. "
     "After False requires the signal to become false before it can trigger "
     "again.");
    const auto preview =
     retrigger == backtest::PyramidingRetrigger::EveryEvaluation
      ? "Every Evaluation"
      : "After False";
    if(ImGui::BeginCombo("##retrigger", preview)) {
      for(const auto [value, title] :
          {std::pair{backtest::PyramidingRetrigger::EveryEvaluation,
                     "Every Evaluation"},
           std::pair{backtest::PyramidingRetrigger::AfterFalse,
                     "After False"}}) {
        const auto selected = retrigger == value;
        if(ImGui::Selectable(title, selected)) {
          retrigger = value;
        }
        if(selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    return retrigger;
  }

  void render_position_form(this auto& self,
                            backtest::Strategy::Position& position,
                            WindowContext& context)
  {
    if(ui::collapsible_section("Entry")) {
      ImGui::PushID("entry");
      auto entry = position.entry();
      ui::field_label("Signal");
      auto signal = entry.signal();
      if(self.render_node(signal, context, ui::NodeField::Condition)) {
        entry.signal(std::move(signal));
      }
      self.render_signal_order(entry, context);
      auto start =
       entry.price_exits_start() == backtest::PriceExitsStart::CurrentBar ? 0
                                                                          : 1;
      ui::field_label(
       "Price Exits Start",
       "When stop losses, trailing stops, and take profits become active.");
      if(ImGui::Combo(
          "##price_exits_start", &start, "Current Bar\0Next Bar\0")) {
        entry.price_exits_start(start == 0
                                 ? backtest::PriceExitsStart::CurrentBar
                                 : backtest::PriceExitsStart::NextBar);
      }
      position.entry(std::move(entry));
      ImGui::PopID();
    }
    {
      const auto exits_header = std::format(
       "Signal Exits ({})###signal_exits_section", position.exits().size());
      if(ui::collapsible_section(exits_header.c_str())) {
        ui::section_description(
         "Close or reduce a position when a condition becomes true. Rules can "
         "run together or activate in sequence.");
        ImGui::PushID("signal_exits");
        auto exits = position.exits();
        position.exits_activation(self.render_exit_activation(
         "##activation", position.exits_activation()));
        if(ImGui::Button(PLUDUX_ICON_ADD " Add Signal Exit")) {
          exits.emplace_back();
        }

        for(auto index = std::size_t{0}; index < exits.size(); ++index) {
          ImGui::PushID(static_cast<int>(index));
          ImGui::Separator();
          ImGui::Text("Signal Exit %zu", index + 1);

          if(ImGui::Button(PLUDUX_ICON_MOVE_UP " Move Up") && index > 0) {
            std::swap(exits[index], exits[index - 1]);
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          if(ImGui::Button(PLUDUX_ICON_MOVE_DOWN " Move Down") &&
             index + 1 < exits.size()) {
            std::swap(exits[index], exits[index + 1]);
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          if(ImGui::Button(PLUDUX_ICON_DELETE " Remove")) {
            exits.erase(exits.begin() + static_cast<std::ptrdiff_t>(index));
            ImGui::PopID();
            break;
          }

          auto& exit = exits[index];
          auto enabled = exit.enabled();
          ui::field_label("Enabled");
          ImGui::Checkbox("##enabled", &enabled);
          exit.enabled(enabled);

          ImGui::BeginDisabled(!enabled);
          ui::field_label("Signal");
          auto signal = exit.signal();
          if(self.render_node(signal, context, ui::NodeField::Condition)) {
            exit.signal(std::move(signal));
          }
          self.render_signal_order(exit, context);

          ImGui::PushID("reduce");
          exit.reduce(self.render_position_reduction(exit.reduce()));
          ImGui::PopID();
          ImGui::EndDisabled();
          ImGui::PopID();
        }

        position.exits(std::move(exits));
        ImGui::PopID();
      }
    }
    if(ui::collapsible_section("Pyramiding", /* default_open= */ false)) {
      ui::section_description(
       "Allow additional entries while a position is already open, up to the "
       "configured number of layers.");
      ImGui::PushID("pyramiding");

      ui::field_label("Signal");
      auto pyramiding = position.pyramiding();

      auto signal = pyramiding.signal();
      if(self.render_node(signal, context, ui::NodeField::Condition)) {
        pyramiding.signal(std::move(signal));
      }

      self.render_signal_order(pyramiding, context);
      pyramiding.retrigger(
       self.render_pyramiding_retrigger(pyramiding.retrigger()));

      auto pyramiding_cooldown = pyramiding.cooldown();
      ui::field_label(
       "Cooldown Bars",
       "Pause all pyramiding processing for this many complete bars after "
       "each accepted entry.");
      if(ui::input_uint32("##cooldown", pyramiding_cooldown)) {
        pyramiding.cooldown(pyramiding_cooldown);
      }

      auto pyramiding_max_layers = pyramiding.max_layers();
      ui::field_label(
       "Max Layers",
       "Maximum number of concurrently accumulated entry layers.");
      if(ui::input_uint32("##max_layers", pyramiding_max_layers, 1)) {
        pyramiding.max_layers(pyramiding_max_layers);
      }
      const auto reference_options =
       std::vector<std::pair<backtest::StopTargetReferencePrice, std::string>>{
        {backtest::StopTargetReferencePrice::LatestEntryPrice,
         "Latest Entry Price"},
        {backtest::StopTargetReferencePrice::AveragePrice, "Average Price"},
        {backtest::StopTargetReferencePrice::InitialEntryPrice,
         "Initial Entry Price"}};
      const auto render_reference_combo =
       [&reference_options](const char* label,
                            const char* id,
                            backtest::StopTargetReferencePrice current) {
         ui::field_label(label);

         auto selected = current;
         auto preview = std::string{"Latest Entry Price"};
         for(const auto& [reference, title] : reference_options) {
           if(reference == current) {
             preview = title;
             break;
           }
         }

         if(ImGui::BeginCombo(id, preview.c_str())) {
           for(const auto& [reference, title] : reference_options) {
             const auto is_selected = selected == reference;
             if(ImGui::Selectable(title.c_str(), is_selected)) {
               selected = reference;
             }
             if(is_selected) {
               ImGui::SetItemDefaultFocus();
             }
           }
           ImGui::EndCombo();
         }

         return selected;
       };

      pyramiding.favorable_stop_target_reference(
       render_reference_combo("Favorable SL/TP reference",
                              "##favorable_stop_target_reference",
                              pyramiding.favorable_stop_target_reference()));
      pyramiding.unfavorable_stop_target_reference(
       render_reference_combo("Unfavorable SL/TP reference",
                              "##unfavorable_stop_target_reference",
                              pyramiding.unfavorable_stop_target_reference()));

      position.pyramiding(std::move(pyramiding));
      ImGui::PopID();
    }
    if(ui::collapsible_section("1R Risk Distance", /* default_open= */ false)) {
      ui::section_description(
       "Define the price distance represented by one unit of risk (1R). It is "
       "used by risk-based sizing and performance metrics.");
      ImGui::PushID("risk_distance");
      auto risk_distance = position.risk_distance();
      ui::field_label("Method");
      self.render_node(risk_distance, context, ui::NodeField::RiskDistance);
      position.risk_distance(std::move(risk_distance));
      ImGui::PopID();
    }
    {
      const auto stop_losses_header = std::format(
       "Stop Losses ({})###stop_losses_section", position.stop_losses().size());
      if(ui::collapsible_section(stop_losses_header.c_str())) {
        ui::section_description(
         "Stop-loss rules cap downside at a calculated or explicit price. "
         "Trailing stops update as price moves favorably.");
        ImGui::PushID("stop_losses");

        auto stop_losses = position.stop_losses();
        position.stop_losses_activation(self.render_exit_activation(
         "##activation", position.stop_losses_activation()));
        if(ImGui::Button(PLUDUX_ICON_ADD " Add Stop Loss")) {
          stop_losses.emplace_back();
        }

        for(auto index = std::size_t{0}; index < stop_losses.size(); ++index) {
          ImGui::PushID(static_cast<int>(index));
          ImGui::Separator();
          ImGui::Text("Stop Loss %zu", index + 1);

          if(ImGui::Button(PLUDUX_ICON_MOVE_UP " Move Up") && index > 0) {
            std::swap(stop_losses[index], stop_losses[index - 1]);
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          if(ImGui::Button(PLUDUX_ICON_MOVE_DOWN " Move Down") &&
             index + 1 < stop_losses.size()) {
            std::swap(stop_losses[index], stop_losses[index + 1]);
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          if(ImGui::Button(PLUDUX_ICON_DELETE " Remove")) {
            stop_losses.erase(stop_losses.begin() +
                              static_cast<std::ptrdiff_t>(index));
            ImGui::PopID();
            break;
          }

          auto& stop_loss = stop_losses[index];
          auto enabled = stop_loss.enabled();
          auto trailing = stop_loss.trailing();
          ui::field_label("Enabled");
          ImGui::Checkbox("##enabled", &enabled);
          ui::field_label("Trailing");
          ImGui::Checkbox("##trailing", &trailing);
          stop_loss.enabled(enabled);
          stop_loss.trailing(trailing);

          ImGui::BeginDisabled(!enabled);
          ImGui::PushID("reduce");
          stop_loss.reduce(self.render_position_reduction(stop_loss.reduce()));
          ImGui::PopID();
          ImGui::EndDisabled();

          ui::field_label("Stop Price");
          auto stop_price = stop_loss.stop_price();
          ImGui::PushID("stop_price");
          self.render_node(stop_price, context);
          ImGui::PopID();
          stop_loss.stop_price(std::move(stop_price));
          ImGui::PopID();
        }

        position.stop_losses(std::move(stop_losses));
        ImGui::PopID();
      }
    }
    {
      const auto take_profits_header =
       std::format("Take Profits ({})###take_profits_section",
                   position.take_profits().size());
      if(ui::collapsible_section(take_profits_header.c_str())) {
        ui::section_description(
         "Take-profit rules close or reduce a position when a favorable price "
         "target is reached.");
        ImGui::PushID("take_profits");

        auto take_profits = position.take_profits();
        position.take_profits_activation(self.render_exit_activation(
         "##activation", position.take_profits_activation()));
        if(ImGui::Button(PLUDUX_ICON_ADD " Add Take Profit")) {
          take_profits.emplace_back();
        }

        for(auto index = std::size_t{0}; index < take_profits.size(); ++index) {
          ImGui::PushID(static_cast<int>(index));
          ImGui::Separator();
          ImGui::Text("Take Profit %zu", index + 1);

          if(ImGui::Button(PLUDUX_ICON_MOVE_UP " Move Up") && index > 0) {
            std::swap(take_profits[index], take_profits[index - 1]);
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          if(ImGui::Button(PLUDUX_ICON_MOVE_DOWN " Move Down") &&
             index + 1 < take_profits.size()) {
            std::swap(take_profits[index], take_profits[index + 1]);
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          if(ImGui::Button(PLUDUX_ICON_DELETE " Remove")) {
            take_profits.erase(take_profits.begin() +
                               static_cast<std::ptrdiff_t>(index));
            ImGui::PopID();
            break;
          }

          auto& take_profit = take_profits[index];
          auto enabled = take_profit.enabled();
          ui::field_label("Enabled");
          ImGui::Checkbox("##enabled", &enabled);
          take_profit.enabled(enabled);

          ImGui::BeginDisabled(!enabled);
          ImGui::PushID("reduce");
          take_profit.reduce(
           self.render_position_reduction(take_profit.reduce()));
          ImGui::PopID();
          ImGui::EndDisabled();

          ui::field_label("Target Price");
          auto target_price = take_profit.target_price();
          ImGui::PushID("target_price");
          self.render_node(target_price, context);
          ImGui::PopID();
          take_profit.target_price(std::move(target_price));
          ImGui::PopID();
        }

        position.take_profits(std::move(take_profits));
        ImGui::PopID();
      }
    }
  }

  auto render_position_reduction(this auto&, double reduce) -> double
  {
    constexpr auto minimum_percent = 0.01;
    constexpr auto maximum_percent = 100.0;
    auto reduce_percent =
     std::clamp(reduce * 100.0, minimum_percent, maximum_percent);

    ui::field_label("Position Reduction (%)");
    ImGui::SliderScalar("##position_reduction",
                        ImGuiDataType_Double,
                        &reduce_percent,
                        &minimum_percent,
                        &maximum_percent,
                        "%.2f%%",
                        ImGuiSliderFlags_AlwaysClamp);

    return reduce_percent / 100.0;
  }
  void
  render_plot_method(this auto& self,
                     ErasedPlotMethod<ErasedPlotMethodContext>& plot_method,
                     WindowContext& context)
  {
    static const auto entries = [] {
      auto result = std::vector<ui::ComboEntry>{};
      for(const auto& id : {"PLOT.LINE",
                            "PLOT.HLINE",
                            "PLOT.HISTOGRAM",
                            "PLOT.MOMENTUM_HISTOGRAM"}) {
        result.push_back(ui::ComboEntry{
         .id = id, .title = get_plot_method_title(id), .category = ""});
      }
      return result;
    }();

    const auto plot_method_id = get_plot_method_id(plot_method);
    const auto combo_preview_value = get_plot_method_title(plot_method_id);
    if(const auto selected = ui::searchable_combo(
        "##plot_method", plot_method_id, combo_preview_value, entries)) {
      plot_method = get_default_plot_method(*selected);
    }

    {
      ImGui::Indent();
      if(auto* method_ptr = plot_method_cast<LinePlotMethod>(plot_method)) {
        self.render_plot_method(*method_ptr, context);
      } else if(auto* method_ptr =
                 plot_method_cast<HLinePlotMethod>(plot_method)) {
        self.render_plot_method(*method_ptr, context);
      } else if(auto* method_ptr =
                 plot_method_cast<HistogramPlotMethod>(plot_method)) {
        self.render_plot_method(*method_ptr, context);
      } else if(auto* method_ptr =
                 plot_method_cast<MomentumHistogramPlotMethod>(plot_method)) {
        self.render_plot_method(*method_ptr, context);
      }
      ImGui::Unindent();
    }
  }

  void render_plot_method(this auto& self,
                          HLinePlotMethod& plot_method,
                          WindowContext& context)
  {
    ui::field_label("Level");
    auto level = plot_method.level();
    if(ImGui::InputDouble("##hline_level", &level, 0.1, 1.0, "%.2f")) {
      plot_method.level(level);
    }

    ui::field_label("Color");
    const auto color_vec = ImGui::ColorConvertU32ToFloat4(plot_method.color());
    auto color = std::array{color_vec.x, color_vec.y, color_vec.z, color_vec.w};
    if(ImGui::ColorEdit4("##hline_color", color.data())) {
      plot_method.color(ImGui::ColorConvertFloat4ToU32(
       {color[0], color[1], color[2], color[3]}));
    }
  }

  template<typename TPlotMethod>
    requires std::same_as<TPlotMethod, LinePlotMethod> ||
             std::same_as<TPlotMethod, HistogramPlotMethod> ||
             std::same_as<TPlotMethod, MomentumHistogramPlotMethod>
  void render_plot_method(this auto& self,
                          TPlotMethod& plot_method,
                          WindowContext& context)
  {
    static const auto source_entries = [] {
      auto result = std::vector<ui::ComboEntry>{};
      for(const auto& id : {"PLOT_SOURCE.SERIES", "PLOT_SOURCE.CONSTANT"}) {
        result.push_back(ui::ComboEntry{
         .id = id, .title = get_plot_source_method_title(id), .category = ""});
      }
      return result;
    }();

    ui::field_label("Source");
    {
      const auto plot_source_id =
       get_plot_source_method_id(plot_method.source());
      const auto combo_preview_value =
       get_plot_source_method_title(plot_source_id);
      if(const auto selected = ui::searchable_combo(
          "##Sources", plot_source_id, combo_preview_value, source_entries)) {
        if(*selected == "PLOT_SOURCE.SERIES" &&
           self.available_series_names_.empty()) {
          const auto error_message = std::format(
           "Cannot select '{}' when there are no available series other "
           "than the current one.",
           get_plot_source_method_title(*selected));
          context.alert(error_message);
        } else {
          auto source = get_default_plot_source_method(*selected);

          if(*selected == "PLOT_SOURCE.SERIES") {
            if(auto* series_source_ptr =
                plot_source_method_cast<SeriesPlotSourceMethod>(source)) {
              const auto first_available_series_name =
               self.available_series_names_.front();
              series_source_ptr->series_name(first_available_series_name);
            }
          }

          plot_method.source(std::move(source));
        }
      }
    }

    ImGui::Indent();
    auto source = plot_method.source();
    self.render_plot_source_method(source, context);
    plot_method.source(std::move(source));
    ImGui::Unindent();

    if constexpr(!std::same_as<TPlotMethod, MomentumHistogramPlotMethod>) {
      ui::field_label("Color");
      const auto color_vec =
       ImGui::ColorConvertU32ToFloat4(plot_method.color());
      auto color =
       std::array{color_vec.x, color_vec.y, color_vec.z, color_vec.w};
      if(ImGui::ColorEdit4("##line_color", color.data())) {
        plot_method.color(ImGui::ColorConvertFloat4ToU32(
         {color[0], color[1], color[2], color[3]}));
      }
    } else {
      const auto render_color = [&](const char* label,
                                    const char* id,
                                    std::uint32_t current_color,
                                    auto set_color) {
        ui::field_label(label);
        const auto color_vec = ImGui::ColorConvertU32ToFloat4(current_color);
        auto color =
         std::array{color_vec.x, color_vec.y, color_vec.z, color_vec.w};
        if(ImGui::ColorEdit4(id, color.data())) {
          set_color(ImGui::ColorConvertFloat4ToU32(
           {color[0], color[1], color[2], color[3]}));
        }
      };

      render_color(
       "Positive rising",
       "##momentum_histogram_positive_rising_color",
       plot_method.positive_rising_color(),
       [&](std::uint32_t color) { plot_method.positive_rising_color(color); });
      render_color(
       "Positive falling",
       "##momentum_histogram_positive_falling_color",
       plot_method.positive_falling_color(),
       [&](std::uint32_t color) { plot_method.positive_falling_color(color); });
      render_color(
       "Negative falling",
       "##momentum_histogram_negative_falling_color",
       plot_method.negative_falling_color(),
       [&](std::uint32_t color) { plot_method.negative_falling_color(color); });
      render_color(
       "Negative rising",
       "##momentum_histogram_negative_rising_color",
       plot_method.negative_rising_color(),
       [&](std::uint32_t color) { plot_method.negative_rising_color(color); });
    }
  }

  void render_plot_source_method(this auto& self,
                                 SeriesPlotSourceMethod& plot_source_method,
                                 WindowContext& context)
  {
    if(self.changed_series_names_.contains(plot_source_method.series_name())) {
      plot_source_method.series_name(
       self.changed_series_names_.at(plot_source_method.series_name()));
    } else if(std::ranges::find(self.available_series_names_,
                                plot_source_method.series_name()) ==
              self.available_series_names_.end()) {
      plot_source_method.series_name("");
    }

    ui::field_label("Series");
    auto series_name = plot_source_method.series_name();
    if(ImGui::BeginCombo("##series_names", series_name.c_str())) {
      for(const auto& available_series_name : self.available_series_names_) {
        const bool is_selected = series_name == available_series_name;
        if(ImGui::Selectable(available_series_name.c_str(), is_selected)) {
          series_name = available_series_name;
        }
      }
      ImGui::EndCombo();
    }

    plot_source_method.series_name(series_name);
  }

  void render_plot_source_method(this auto& self,
                                 ConstantPlotSourceMethod& plot_source_method,
                                 WindowContext& context)
  {
    ui::field_label("Value");
    auto value = plot_source_method.value();
    if(ImGui::InputDouble("##constant_value", &value, 0.1, 1.0, "%.2f")) {
      plot_source_method.value(value);
    }
  }

  void render_plot_source_method(
   this auto& self,
   ErasedPlotSourceMethod<ErasedPlotMethodContext>& plot_source_method,
   WindowContext& context)
  {
    if(auto* method_ptr =
        plot_source_method_cast<SeriesPlotSourceMethod>(plot_source_method)) {
      self.render_plot_source_method(*method_ptr, context);
    } else if(auto* method_ptr =
               plot_source_method_cast<ConstantPlotSourceMethod>(
                plot_source_method)) {
      self.render_plot_source_method(*method_ptr, context);
    } else {
      self.render_plot_source_method(*method_ptr, context);
    }
  }

  bool submit_strategy_changes(this auto& self, WindowContext& context)
  {
    if(!context.prepare_resource_name<backtest::StrategyStoreHandle>(
        *self.editing_strategy_ptr_, self.selected_strategy_handle_opt_)) {
      return false;
    }
    context.push_edit(
     self.selected_strategy_handle_opt_ ? "Edit Strategy" : "Add Strategy",
     [strategy_handle_opt = self.selected_strategy_handle_opt_,
      edit_strategy_ptr =
       self.editing_strategy_ptr_](ApplicationState& app_state) {
       if(!strategy_handle_opt) {
         app_state.add_strategy(std::move(*edit_strategy_ptr));
         return;
       }

       app_state.update_strategy(strategy_handle_opt.value(), *edit_strategy_ptr);
     });
    return true;
  }

  void reset(this auto& self)
  {
    self.current_page_ = Page::List;
    self.selected_strategy_handle_opt_ = std::nullopt;
    self.editing_strategy_ptr_ = nullptr;
    self.editor_baseline_ptr_ = nullptr;
    self.available_series_names_.clear();
    self.changed_series_names_.clear();
  }
};

} // namespace pludux::apps
