module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <format>
#include <fstream>
#include <functional>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#ifdef __EMSCRIPTEN__
#include "../emscripten_js_imports.hpp"
#else
#include <nfd.hpp>
#endif

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

export module pludux.apps.backtest:windows.calls_window;

import pludux.backtest;
import :window_context;

export namespace pludux::apps {

class CallsWindow {
public:
  void discard_draft()
  {
    draft_.reset();
    rename_.reset();
    error_.clear();
#ifdef __EMSCRIPTEN__
    upload_active_ = false;
#endif
  }

  void render(WindowContext& context)
  {
    if(ImGui::Begin("Calls")) {
      if(draft_)
        render_import(context);
      else
        render_resources(context);
      if(!error_.empty())
        ImGui::TextWrapped("%s", error_.c_str());
    }
    ImGui::End();
  }

private:
  struct ImportDraft {
    backtest::CallTable csv;
    backtest::CallColumns columns;
    std::set<std::string> tags;
    backtest::CallImportFieldSelection fields;
    backtest::CallStoreHandle target;
    std::string name;
  };

  backtest::CallStoreHandle selected_;
  std::optional<ImportDraft> draft_;
  std::optional<std::string> rename_;
  std::string error_;
#ifdef __EMSCRIPTEN__
  bool upload_active_{};
  backtest::CallStoreHandle upload_target_;
#endif

  void render_resources(WindowContext& context)
  {
    const auto& state = context.app_state();
    const auto duplicates =
     state.duplicate_resource_names<backtest::CallStoreHandle>();
    if(ImGui::Button("Import New Call"))
      open_csv({});
    if(!state.get_call_if_present(selected_)) {
      selected_ = state.get_call_handles().empty()
                   ? backtest::CallStoreHandle{}
                   : state.get_call_handles().front();
      rename_.reset();
    }

    if(ImGui::BeginChild("call_resources",
                         ImVec2(0, ImGui::GetFrameHeightWithSpacing() * 4),
                         ImGuiChildFlags_Borders)) {
      for(const auto handle : state.get_call_handles()) {
        const auto* call = state.get_call_if_present(handle);
        if(!call)
          continue;
        ImGui::PushID(static_cast<int>(handle.slot_index()));
        const auto label =
         WindowContext::resource_label(call->name(), duplicates);
        if(ImGui::Selectable(label.c_str(), selected_ == handle)) {
          selected_ = handle;
          rename_.reset();
          error_.clear();
        }
        ImGui::PopID();
      }
    }
    ImGui::EndChild();

    const auto* call = state.get_call_if_present(selected_);
    if(!call)
      return;

    ImGui::SeparatorText(call->name().c_str());
    if(ImGui::Button("Replace Records"))
      open_csv(selected_);
    ImGui::SameLine();
    if(ImGui::Button("Rename"))
      rename_ = call->name();
    ImGui::SameLine();
    const auto in_use = state.call_in_use(selected_);
    ImGui::BeginDisabled(in_use);
    if(ImGui::Button("Delete")) {
      context.push_edit("Delete Call",
                        [handle = selected_](ApplicationState& candidate) {
                          candidate.remove_call(handle);
                        });
      rename_.reset();
    }
    ImGui::EndDisabled();
    if(in_use && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("This Call is selected by a System.");

    if(rename_) {
      ImGui::InputText("Name", &*rename_);
      if(ImGui::Button("Save Name")) {
        auto updated = *call;
        updated.name(*rename_);
        if(context.prepare_resource_name<backtest::CallStoreHandle>(
            updated, std::optional{selected_})) {
          context.push_edit("Rename Call",
                            [handle = selected_, call = std::move(updated)](
                             ApplicationState& candidate) mutable {
                              candidate.update_call(handle, std::move(call));
                            });
          rename_.reset();
        }
      }
      ImGui::SameLine();
      if(ImGui::Button("Cancel Rename"))
        rename_.reset();
    }

    ImGui::Text("%zu records", call->records().size());
    render_list(call->records());
  }

  static bool select_column(const char* label,
                            const std::vector<std::string>& headers,
                            std::string& column,
                            bool optional = false)
  {
    const auto* preview =
     column.empty() ? optional ? "None" : "Select a column" : column.c_str();
    if(!ImGui::BeginCombo(label, preview))
      return false;
    auto changed = false;
    if(optional && ImGui::Selectable("None", column.empty())) {
      changed = !column.empty();
      column.clear();
    }
    for(std::size_t i = 0; i < headers.size(); ++i) {
      const auto& header = headers[i];
      ImGui::PushID(static_cast<int>(i));
      if(!header.empty() &&
         ImGui::Selectable(header.c_str(), column == header)) {
        changed = column != header;
        column = header;
      }
      ImGui::PopID();
    }
    ImGui::EndCombo();
    return changed;
  }

  void render_import(WindowContext& context)
  {
    auto& draft = *draft_;
    const auto* target = context.app_state().get_call_if_present(draft.target);
    ImGui::SeparatorText(draft.target.valid() ? "Replace Records"
                                              : "Import New Call");
    if(!draft.target.valid()) {
      if(ImGui::InputText("Name", &draft.name)) {
        error_.clear();
      }
    } else if(target)
      ImGui::TextUnformatted(target->name().c_str());
    else
      ImGui::TextUnformatted("The selected Call is unavailable.");
    ImGui::TextUnformatted(draft.csv.name.c_str());
    const auto datetime_changed =
     select_column("Datetime", draft.csv.headers, draft.columns.datetime);
    const auto asset_changed =
     select_column("Asset", draft.csv.headers, draft.columns.asset);
    if(select_column("Tag", draft.csv.headers, draft.columns.tag, true)) {
      draft.fields = {};
      load_tags(draft);
    } else if(datetime_changed || asset_changed) {
      update_fields(draft);
      error_.clear();
    }
    for(const auto& tag : draft.tags) {
      ImGui::PushID(tag.c_str());
      if(ImGui::TreeNode(
          "##call_import_tag", "%s", tag.empty() ? "Untagged" : tag.c_str())) {
        auto& columns = draft.fields.selected[tag];
        for(std::size_t i = 0; i < draft.fields.available.size(); ++i) {
          const auto& header = draft.fields.available[i];
          auto selected = std::ranges::find(columns, header) != columns.end();
          ImGui::PushID(static_cast<int>(i));
          if(ImGui::Checkbox(header.c_str(), &selected)) {
            error_.clear();
            if(selected)
              columns.push_back(header);
            else
              std::erase(columns, header);
          }
          ImGui::PopID();
        }
        ImGui::TreePop();
      }
      ImGui::PopID();
    }

    const auto ready = !draft.columns.datetime.empty() &&
                       !draft.columns.asset.empty() &&
                       (!draft.target.valid() || target != nullptr);
    ImGui::BeginDisabled(!ready);
    if(ImGui::Button(draft.target.valid() ? "Replace Records"
                                          : "Import Call")) {
      try {
        const auto name =
         target
          ? target->name()
          : context.app_state()
             .checked_resource_name<backtest::CallStoreHandle>(draft.name);
        auto call =
         backtest::Call{name,
                        backtest::import_calls(
                         draft.csv, draft.columns, draft.fields.selected)};
        if(draft.target.valid()) {
          context.push_edit("Replace Call Records",
                            [handle = draft.target, call = std::move(call)](
                             ApplicationState& state) mutable {
                              state.update_call(handle, std::move(call));
                            });
        } else {
          context.push_edit(
           "Import Call",
           [this, call = std::move(call)](ApplicationState& state) mutable {
             if(const auto added = state.add_call(std::move(call)))
               selected_ = *added;
           });
        }
        draft_.reset();
        error_.clear();
      } catch(const std::exception& error) {
        error_ = error.what();
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(ImGui::Button("Cancel import"))
      discard_draft();
  }

  void load_tags(ImportDraft& draft)
  {
    draft.tags.clear();
    try {
      draft.tags = backtest::call_import_tags(draft.csv, draft.columns.tag);
      update_fields(draft);
      error_.clear();
    } catch(const std::exception& error) {
      error_ = error.what();
    }
  }

  static void update_fields(ImportDraft& draft)
  {
    backtest::update_call_import_fields(
     draft.fields, draft.csv, draft.columns, draft.tags, !draft.target.valid());
  }

  static void render_list(const backtest::CallRecords& records)
  {
    if(!ImGui::BeginTable("Call Records",
                          4,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_ScrollY))
      return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Datetime");
    ImGui::TableSetupColumn("Asset");
    ImGui::TableSetupColumn("Tag");
    ImGui::TableSetupColumn("Fields");
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(records.size()));
    while(clipper.Step()) {
      for(auto i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
        const auto& call = records[i];
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Text("%.17g", call.datetime);
        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(call.asset.c_str());
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(call.tag.empty() ? "Untagged"
                                                : call.tag.c_str());
        ImGui::TableSetColumnIndex(3);
        auto values = std::string{};
        for(const auto& [name, value] : call.fields) {
          if(!values.empty())
            values += ", ";
          values += name + " = ";
          values += std::isnan(value) ? "NaN" : std::format("{:.17g}", value);
        }
        ImGui::TextUnformatted(values.c_str());
      }
    }
    ImGui::EndTable();
  }

  void load_csv(std::string name,
                std::istream& input,
                backtest::CallStoreHandle target)
  {
    try {
      auto draft = ImportDraft{backtest::read_call_csv(input, name)};
      draft.target = target;
      draft.name = name.substr(0, name.find_last_of('.'));
      rename_.reset();
      const auto default_column = [&](const std::string& conventional) {
        return std::ranges::count(draft.csv.headers, conventional) == 1
                ? conventional
                : std::string{};
      };
      draft.columns = {default_column("Datetime"),
                       default_column("Asset"),
                       default_column("Tag")};
      load_tags(draft);
      draft_ = std::move(draft);
    } catch(const std::exception& error) {
      error_ = error.what();
    }
  }

  void open_csv(backtest::CallStoreHandle target)
  {
#ifdef __EMSCRIPTEN__
    using Callback =
     std::function<void(const std::string&, const std::string&, void*)>;
    static const auto callback = Callback{[](const std::string& filename,
                                             const std::string& contents,
                                             void* target) {
      auto& window = *static_cast<CallsWindow*>(target);
      if(!window.upload_active_)
        return;
      window.upload_active_ = false;
      auto input = std::istringstream{contents};
      window.load_csv(filename, input, window.upload_target_);
    }};
    upload_target_ = target;
    upload_active_ = true;
    pludux_js_open_named_text_file(".csv", &callback, this);
#else
    const auto guard = NFD::Guard{};
    auto path = NFD::UniquePath{};
    constexpr auto filters =
     std::array<nfdfilteritem_t, 1>{{{"CSV files", "csv"}}};
    const auto result = NFD::OpenDialog(path, filters.data(), filters.size());
    if(result == NFD_ERROR) {
      error_ = NFD::GetError();
    } else if(result == NFD_OKAY) {
      const auto file = std::string{path.get()};
      auto input = std::ifstream{file, std::ios::binary};
      if(!input)
        error_ = "Could not open the CSV file";
      else
        load_csv(file.substr(file.find_last_of("/\\") + 1), input, target);
    }
#endif
  }
};

} // namespace pludux::apps
