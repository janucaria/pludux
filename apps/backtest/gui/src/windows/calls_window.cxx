module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <format>
#include <fstream>
#include <functional>
#include <map>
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
import pludux.apps.backtest.watchlist_draft;
import :window_context;

export namespace pludux::apps {

class CallsWindow {
public:
  void discard_draft(this CallsWindow& self)
  {
    self.draft_.reset();
    self.repair_.reset();
    self.rename_.reset();
    self.error_.clear();
#ifdef __EMSCRIPTEN__
    self.upload_active_ = false;
#endif
  }

  void render(this CallsWindow& self, WindowContext& context)
  {
    if(ImGui::Begin("Calls")) {
      if(self.draft_)
        self.render_import(context);
      else if(self.repair_)
        self.render_repair(context);
      else
        self.render_resources(context);
      if(!self.error_.empty())
        ImGui::TextWrapped("%s", self.error_.c_str());
    }
    ImGui::End();
  }

private:
  using AssetMatches = std::map<std::string, ImportedAssetMatch>;

  struct ImportDraft {
    backtest::CallTable csv;
    backtest::CallColumns columns;
    std::set<std::string> tags;
    backtest::CallImportFieldSelection fields;
    backtest::CallStoreHandle target;
    std::string name;
    AssetMatches assets;
    bool refresh_assets{true};
  };

  struct RepairDraft {
    backtest::CallStoreHandle target;
    backtest::Call original;
    AssetMatches assets;
  };

  backtest::CallStoreHandle selected_;
  std::optional<ImportDraft> draft_;
  std::optional<RepairDraft> repair_;
  std::optional<std::string> rename_;
  std::string error_;
#ifdef __EMSCRIPTEN__
  bool upload_active_{};
  backtest::CallStoreHandle upload_target_;
#endif

  void render_resources(this CallsWindow& self, WindowContext& context)
  {
    const auto& state = context.app_state();
    const auto duplicates =
     state.duplicate_resource_names<backtest::CallStoreHandle>();
    if(ImGui::Button("Import New Call"))
      self.open_csv({});
    if(!state.get_call_if_present(self.selected_)) {
      self.selected_ = state.get_call_handles().empty()
                        ? backtest::CallStoreHandle{}
                        : state.get_call_handles().front();
      self.rename_.reset();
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
        if(ImGui::Selectable(label.c_str(), self.selected_ == handle)) {
          self.selected_ = handle;
          self.rename_.reset();
          self.error_.clear();
        }
        ImGui::PopID();
      }
    }
    ImGui::EndChild();

    const auto* call = state.get_call_if_present(self.selected_);
    if(!call)
      return;

    ImGui::SeparatorText(call->name().c_str());
    if(ImGui::Button("Replace Records"))
      self.open_csv(self.selected_);
    if(std::ranges::any_of(call->records(), [&](const auto& record) {
         return !state.get_asset_if_present(record.asset_handle);
       })) {
      ImGui::SameLine();
      if(ImGui::Button("Resolve Assets")) {
        self.repair_ = RepairDraft{self.selected_, *call, {}};
        for(const auto& record : call->records()) {
          if(!state.get_asset_if_present(record.asset_handle) &&
             !self.repair_->assets.contains(record.asset))
            self.repair_->assets.emplace(
             record.asset, match_imported_asset(record.asset, state));
        }
        self.error_.clear();
      }
    }
    ImGui::SameLine();
    if(ImGui::Button("Rename"))
      self.rename_ = call->name();
    ImGui::SameLine();
    const auto in_use = state.call_in_use(self.selected_);
    ImGui::BeginDisabled(in_use);
    if(ImGui::Button("Delete")) {
      context.push_edit("Delete Call",
                        [handle = self.selected_](ApplicationState& candidate) {
                          candidate.remove_call(handle);
                        });
      self.rename_.reset();
    }
    ImGui::EndDisabled();
    if(in_use && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("This Call is selected by a System.");

    if(self.rename_) {
      ImGui::InputText("Name", &*self.rename_);
      if(ImGui::Button("Save Name")) {
        auto updated = *call;
        updated.name(*self.rename_);
        if(context.prepare_resource_name<backtest::CallStoreHandle>(
            updated, std::optional{self.selected_})) {
          context.push_edit(
           "Rename Call",
           [handle = self.selected_,
            call = std::move(updated)](ApplicationState& candidate) mutable {
             candidate.update_call(handle, std::move(call));
           });
          self.rename_.reset();
        }
      }
      ImGui::SameLine();
      if(ImGui::Button("Cancel Rename"))
        self.rename_.reset();
    }

    ImGui::Text("%zu records", call->records().size());
    render_list(call->records(), state);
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

  void render_import(this CallsWindow& self, WindowContext& context)
  {
    auto& draft = *self.draft_;
    const auto* target = context.app_state().get_call_if_present(draft.target);
    ImGui::SeparatorText(draft.target.valid() ? "Replace Records"
                                              : "Import New Call");
    if(!draft.target.valid()) {
      if(ImGui::InputText("Name", &draft.name)) {
        self.error_.clear();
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
    if(datetime_changed || asset_changed)
      self.error_.clear();
    if(asset_changed || draft.refresh_assets) {
      draft.refresh_assets = false;
      draft.assets.clear();
      if(!draft.columns.asset.empty()) {
        try {
          for(const auto& name :
              backtest::call_import_asset_names(draft.csv, draft.columns.asset))
            draft.assets.emplace(
             name, match_imported_asset(name, context.app_state()));
        } catch(const std::exception& error) {
          self.error_ = error.what();
        }
      }
    }
    if(select_column("Tag", draft.csv.headers, draft.columns.tag, true)) {
      draft.fields = {};
      self.load_tags(draft);
    } else if(datetime_changed || asset_changed) {
      update_fields(draft);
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
            self.error_.clear();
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

    const auto resolved =
     self.render_asset_matches(draft.assets, context.app_state());
    const auto ready = resolved && !draft.columns.datetime.empty() &&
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
        const auto links = asset_links(draft.assets);
        auto call = backtest::Call{
         name,
         backtest::import_calls(
          draft.csv, draft.columns, draft.fields.selected, &links)};
        if(draft.target.valid()) {
          context.push_edit("Replace Call Records",
                            [handle = draft.target, call = std::move(call)](
                             ApplicationState& state) mutable {
                              state.update_call(handle, std::move(call));
                            });
        } else {
          context.push_edit(
           "Import Call",
           [window = &self,
            call = std::move(call)](ApplicationState& state) mutable {
             if(const auto added = state.add_call(std::move(call)))
               window->selected_ = *added;
           });
        }
        self.draft_.reset();
        self.error_.clear();
      } catch(const std::exception& error) {
        self.error_ = error.what();
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(ImGui::Button("Cancel import"))
      self.discard_draft();
  }

  bool render_asset_matches(this CallsWindow& self,
                            AssetMatches& matches,
                            const ApplicationState& state)
  {
    if(!matches.empty())
      ImGui::SeparatorText("Asset Resolution");
    auto ready = true;
    for(auto& [name, match] : matches) {
      ImGui::PushID(name.c_str());
      ImGui::TextUnformatted(name.c_str());
      const auto* selected = state.get_asset_if_present(match.selected);
      if(!selected) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s",
                            match.candidates.size() > 1 ? "Multiple matches"
                                                        : "No current match");
      }
      if(const auto handle = WindowContext::select_asset(
          "##resolve",
          selected ? selected->name().c_str() : "Select Asset...",
          state);
         handle.valid()) {
        match.selected = handle;
        self.error_.clear();
      }
      ready &= state.get_asset_if_present(match.selected) != nullptr;
      ImGui::PopID();
    }
    return ready;
  }

  static auto asset_links(const AssetMatches& matches)
   -> backtest::CallAssetLinks
  {
    auto links = backtest::CallAssetLinks{};
    for(const auto& [name, match] : matches)
      links.emplace(name, match.selected);
    return links;
  }

  void render_repair(this CallsWindow& self, WindowContext& context)
  {
    auto& draft = *self.repair_;
    const auto& state = context.app_state();
    const auto* target = state.get_call_if_present(draft.target);
    ImGui::SeparatorText("Resolve Assets");
    const auto ready = self.render_asset_matches(draft.assets, state);
    const auto unchanged = target && target->same_records(draft.original);
    if(!unchanged)
      ImGui::TextDisabled("The selected Call changed. Reopen Resolve Assets.");
    ImGui::BeginDisabled(!ready || !unchanged);
    if(ImGui::Button("Save Asset Links")) {
      try {
        auto call =
         state.resolve_call_assets(*target, asset_links(draft.assets));
        context.push_edit("Resolve Call Assets",
                          [handle = draft.target, call = std::move(call)](
                           ApplicationState& candidate) mutable {
                            candidate.update_call(handle, std::move(call));
                          });
        self.discard_draft();
      } catch(const std::exception& error) {
        self.error_ = error.what();
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(ImGui::Button("Cancel"))
      self.discard_draft();
  }

  void load_tags(this CallsWindow& self, ImportDraft& draft)
  {
    draft.tags.clear();
    try {
      draft.tags = backtest::call_import_tags(draft.csv, draft.columns.tag);
      update_fields(draft);
      self.error_.clear();
    } catch(const std::exception& error) {
      self.error_ = error.what();
    }
  }

  static void update_fields(ImportDraft& draft)
  {
    backtest::update_call_import_fields(
     draft.fields, draft.csv, draft.columns, draft.tags, !draft.target.valid());
  }

  static void render_list(const backtest::CallRecords& records,
                          const ApplicationState& state)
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
        ImGui::TextUnformatted(format_candle_datetime(call.datetime).c_str());
        ImGui::TableSetColumnIndex(1);
        if(const auto* asset = state.get_asset_if_present(call.asset_handle))
          ImGui::TextUnformatted(asset->name().c_str());
        else
          ImGui::Text("%s (Dangling Asset)", call.asset.c_str());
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

  void load_csv(this CallsWindow& self,
                std::string name,
                std::istream& input,
                backtest::CallStoreHandle target)
  {
    try {
      auto draft = ImportDraft{backtest::read_call_csv(input, name)};
      draft.target = target;
      draft.name = name.substr(0, name.find_last_of('.'));
      self.rename_.reset();
      const auto default_column = [&](const std::string& conventional) {
        return std::ranges::count(draft.csv.headers, conventional) == 1
                ? conventional
                : std::string{};
      };
      draft.columns = {default_column("Datetime"),
                       default_column("Asset"),
                       default_column("Tag")};
      self.load_tags(draft);
      self.draft_ = std::move(draft);
    } catch(const std::exception& error) {
      self.error_ = error.what();
    }
  }

  void open_csv(this CallsWindow& self, backtest::CallStoreHandle target)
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
    self.upload_target_ = target;
    self.upload_active_ = true;
    pludux_js_open_named_text_file(".csv", &callback, &self);
#else
    const auto guard = NFD::Guard{};
    auto path = NFD::UniquePath{};
    constexpr auto filters =
     std::array<nfdfilteritem_t, 1>{{{"CSV files", "csv"}}};
    const auto result = NFD::OpenDialog(path, filters.data(), filters.size());
    if(result == NFD_ERROR) {
      self.error_ = NFD::GetError();
    } else if(result == NFD_OKAY) {
      const auto file = std::string{path.get()};
      auto input = std::ifstream{file, std::ios::binary};
      if(!input)
        self.error_ = "Could not open the CSV file";
      else
        self.load_csv(file.substr(file.find_last_of("/\\") + 1), input, target);
    }
#endif
  }
};

} // namespace pludux::apps
