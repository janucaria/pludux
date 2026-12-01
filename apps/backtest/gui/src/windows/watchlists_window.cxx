module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <optional>
#include <ranges>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#ifdef __EMSCRIPTEN__
#include "../emscripten_js_imports.hpp"
#else
#include <nfd.hpp>
#endif

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "../ui/pludux_icons.hpp"

export module pludux.apps.backtest:windows.watchlists_window;

import pludux.backtest;
import pludux.apps.backtest.watchlist_draft;
import :ui.widgets;
import :window_context;

export namespace pludux::apps {

class WatchlistsWindow {
public:
  void render(this WatchlistsWindow& self, WindowContext& context)
  {
    if(ImGui::Begin("Watchlists")) {
      if(self.editing_) {
        self.render_editor(context);
      } else {
        self.render_list(context);
      }
    }
    ImGui::End();
  }

  void discard_draft(this WatchlistsWindow& self) noexcept
  {
    self.editing_.reset();
    self.editing_handle_.reset();
    self.error_.clear();
    self.asset_choices_.clear();
    self.show_automatic_matches_ = false;
#ifdef __EMSCRIPTEN__
    self.upload_active_ = false;
    self.uploaded_json_.reset();
#endif
  }

private:
  struct AssetChoice {
    std::string label;
    backtest::AssetStoreHandle handle;
    std::optional<std::size_t> row;
    bool included;
  };

  std::optional<backtest::WatchlistStoreHandle> editing_handle_;
  std::optional<WatchlistDraft> editing_;
  std::string error_;
  ImGuiTextFilter filter_;
  ImGuiTextFilter asset_filter_;
  std::vector<AssetChoice> asset_choices_;
  bool show_automatic_matches_{};
#ifdef __EMSCRIPTEN__
  bool upload_active_{};
  std::optional<std::string> uploaded_json_;
#endif

  void load_json(std::istream& input, const ApplicationState& state)
  {
    discard_draft();
    try {
      editing_ = import_watchlist_draft(input, state);
    } catch(const std::exception& error) {
      error_ = error.what();
    }
  }

  void open_json(const ApplicationState& state)
  {
    error_.clear();
#ifdef __EMSCRIPTEN__
    using Callback =
     std::function<void(const std::string&, const std::string&, void*)>;
    static const auto callback = Callback{
     [](const std::string&, const std::string& contents, void* target) {
       auto& window = *static_cast<WatchlistsWindow*>(target);
       if(window.upload_active_) {
         window.upload_active_ = false;
         window.uploaded_json_ = contents;
       }
     }};
    upload_active_ = true;
    pludux_js_open_named_text_file(".json", &callback, this);
#else
    const auto guard = NFD::Guard{};
    auto path = NFD::UniquePathU8{};
    constexpr auto filters =
     std::array<nfdu8filteritem_t, 1>{{{"JSON files", "json"}}};
    const auto result = NFD::OpenDialog(path, filters.data(), filters.size());
    if(result == NFD_ERROR) {
      error_ = NFD::GetError();
    } else if(result == NFD_OKAY) {
      const auto filename = std::string_view{path.get()};
      const auto utf8 = std::u8string{filename.begin(), filename.end()};
      auto input = std::ifstream{std::filesystem::path{utf8}, std::ios::binary};
      if(input) {
        load_json(input, state);
      } else {
        error_ = "Could not open the Watchlist JSON file";
      }
    }
#endif
  }

  void render_list(this WatchlistsWindow& self, WindowContext& context)
  {
    auto& state = context.app_state();
#ifdef __EMSCRIPTEN__
    if(self.uploaded_json_) {
      auto input = std::istringstream{std::move(*self.uploaded_json_)};
      self.load_json(input, state);
      if(self.editing_)
        return;
    }
#endif
    if(ImGui::Button(PLUDUX_ICON_ADD " New Watchlist")) {
      self.discard_draft();
      self.editing_.emplace();
      return;
    }
    ImGui::SameLine();
    if(ImGui::Button("Import JSON...")) {
      self.open_json(state);
      if(self.editing_)
        return;
    }
    if(!self.error_.empty())
      ImGui::TextWrapped("%s", self.error_.c_str());

    ImGui::Spacing();
    ui::search_filter(self.filter_, "##watchlists_search");
    ImGui::BeginChild("watchlists_list");
    const auto& handles = state.get_watchlist_handles();
    const auto duplicates =
     state.duplicate_resource_names<backtest::WatchlistStoreHandle>();
    auto visible = std::size_t{};
    for(auto index = std::size_t{}; index < handles.size(); ++index) {
      const auto handle = handles[index];
      const auto* watchlist = state.get_watchlist_if_present(handle);
      if(!watchlist || !self.filter_.PassFilter(watchlist->name().c_str())) {
        continue;
      }
      ++visible;
      ImGui::PushID(static_cast<int>(handle.slot_index()));
      ImGui::PushID(static_cast<int>(handle.generation()));
      const auto row_start = ImGui::GetCursorScreenPos();
      const auto row_width = ImGui::GetContentRegionAvail().x;
      const auto label =
       WindowContext::resource_label(watchlist->name(), duplicates);
      ImGui::TextUnformatted(label.c_str());
      ImGui::TextDisabled("%zu initial, %zu events",
                          watchlist->asset_handles().size(),
                          watchlist->events().size());
      const auto action = ui::resource_row_actions(
       row_start, row_width, index, handles.size(), true, true);
      if(action == ui::ResourceRowAction::Edit) {
        self.discard_draft();
        self.editing_handle_ = handle;
        self.editing_ = edit_watchlist_draft(*watchlist);
      } else if(action == ui::ResourceRowAction::Duplicate) {
        context.push_edit("Duplicate Watchlist", [handle](ApplicationState& s) {
          auto copy = s.get_watchlist(handle);
          copy.name(
           s.copy_resource_name<backtest::WatchlistStoreHandle>(copy.name()));
          s.add_watchlist(std::move(copy));
        });
      } else if(action == ui::ResourceRowAction::MoveUp) {
        context.push_edit("Move Watchlist Up", [index](ApplicationState& s) {
          s.reorder_list_watchlist(index, index - 1);
        });
      } else if(action == ui::ResourceRowAction::MoveDown) {
        context.push_edit("Move Watchlist Down", [index](ApplicationState& s) {
          s.reorder_list_watchlist(index, index + 1);
        });
      } else if(action == ui::ResourceRowAction::Delete) {
        context.push_edit("Delete Watchlist", [handle](ApplicationState& s) {
          s.remove_watchlist(handle);
        });
      }
      ImGui::Separator();
      ImGui::PopID();
      ImGui::PopID();
    }
    if(handles.empty()) {
      ImGui::TextDisabled("No watchlists yet. Create one to get started.");
    } else if(visible == 0) {
      ImGui::TextDisabled("No watchlists match this search.");
    }
    ImGui::EndChild();
  }

  static auto select_asset(const char* id,
                           const char* preview,
                           const ApplicationState& state)
   -> backtest::AssetStoreHandle
  {
    auto selected = backtest::AssetStoreHandle{};
    if(ImGui::BeginCombo(id, preview)) {
      const auto duplicates =
       state.duplicate_resource_names<backtest::AssetStoreHandle>();
      for(const auto handle : state.get_asset_handles()) {
        const auto* asset = state.get_asset_if_present(handle);
        if(!asset)
          continue;
        auto label = std::string{asset->name()};
        if(duplicates.contains(backtest::Workspace::resource_name_key(label)))
          label += std::format(" (Asset {})", handle.slot_index());
        ImGui::PushID(static_cast<int>(handle.slot_index()));
        ImGui::PushID(static_cast<int>(handle.generation()));
        if(ImGui::Selectable(label.c_str()))
          selected = handle;
        ImGui::PopID();
        ImGui::PopID();
      }
      ImGui::EndCombo();
    }
    return selected;
  }

  void render_resolution(WatchlistDraft& draft, const ApplicationState& state)
  {
    auto names = std::set<std::string>{};
    const auto collect = [&](const WatchlistAssetReference& reference) {
      if(const auto* name = std::get_if<std::string>(&reference))
        names.insert(*name);
    };
    for(const auto& reference : draft.initial_assets)
      collect(reference);
    for(const auto& date : draft.dates)
      for(const auto& change : date.changes)
        collect(change.asset);
    if(names.empty())
      return;

    ImGui::SeparatorText("Imported Asset Names");
    ImGui::Checkbox("Show automatic matches", &show_automatic_matches_);
    for(const auto& name : names) {
      auto& match = draft.matches.at(name);
      const auto* selected = state.get_asset_if_present(match.selected);
      const auto automatic = selected && match.candidates.size() == 1 &&
                             match.selected == match.candidates.front();
      if(automatic && !show_automatic_matches_)
        continue;
      ImGui::PushID(name.c_str());
      ImGui::TextUnformatted(name.c_str());
      if(!selected) {
        const auto* reason =
         match.candidates.size() > 1 ? "Multiple matches" : "No current match";
        ImGui::SameLine();
        ImGui::TextDisabled("%s", reason);
      }
      const auto discard_width =
       ImGui::CalcTextSize("Discard").x + 2 * ImGui::GetStyle().FramePadding.x;
      const auto picker_width = ImGui::GetContentRegionAvail().x -
                                discard_width - ImGui::GetStyle().ItemSpacing.x;
      if(picker_width > ImGui::GetFrameHeight())
        ImGui::SetNextItemWidth(picker_width);
      if(const auto handle =
          select_asset("##resolve",
                       selected ? selected->name().c_str() : "Select Asset...",
                       state);
         handle.valid()) {
        match.selected = handle;
      }
      if(picker_width > ImGui::GetFrameHeight())
        ImGui::SameLine();
      if(ImGui::Button("Discard"))
        draft.discard_asset_name(name);
      if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Remove this name from Initial Assets and all dates");
      ImGui::PopID();
    }
  }

  auto render_asset_picker(const char* title,
                           const WatchlistDraft& draft,
                           const ApplicationState& state,
                           const auto& rows,
                           const auto& asset_reference,
                           const auto& in_section)
   -> std::optional<WatchlistAssetListEdit>
  {
    if(ImGui::Button("Edit Assets...")) {
      asset_choices_.clear();
      asset_filter_.Clear();
      const auto duplicates =
       state.duplicate_resource_names<backtest::AssetStoreHandle>();
      const auto asset_label = [&](const auto& asset, auto handle) {
        auto label = std::string{asset.name()};
        if(duplicates.contains(backtest::Workspace::resource_name_key(label)))
          label += std::format(" (Asset {})", handle.slot_index());
        return label;
      };
      auto listed =
       std::set<std::pair<backtest::StoreIndex, backtest::StoreGeneration>>{};
      for(auto index = std::size_t{}; index < rows.size(); ++index) {
        const auto& row = rows[index];
        const auto& reference = asset_reference(row);
        const auto handle = draft.asset_handle(reference);
        listed.emplace(handle.slot_index(), handle.generation());
        if(!in_section(row))
          continue;
        const auto* asset = state.get_asset_if_present(handle);
        auto label = asset ? asset_label(*asset, handle) : "Missing Asset";
        if(const auto* name = std::get_if<std::string>(&reference)) {
          if(!asset || *name != asset->name())
            label = *name + " -> " + (asset ? label : "Unresolved");
        }
        asset_choices_.push_back({std::move(label), handle, index, true});
      }
      for(const auto handle : state.get_asset_handles()) {
        if(listed.contains({handle.slot_index(), handle.generation()}))
          continue;
        if(const auto* asset = state.get_asset_if_present(handle))
          asset_choices_.push_back(
           {asset_label(*asset, handle), handle, std::nullopt, false});
      }
      ImGui::OpenPopup(title);
    }

    auto edit = std::optional<WatchlistAssetListEdit>{};
    if(!ImGui::IsPopupOpen(title))
      return edit;
    const auto& work_size = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(
     ImVec2{std::min(36 * ImGui::GetFontSize(), 0.9f * work_size.x),
            std::min(29 * ImGui::GetFontSize(), 0.9f * work_size.y)},
     ImGuiCond_Appearing);
    if(!ImGui::BeginPopupModal(
        title, nullptr, ImGuiWindowFlags_NoSavedSettings))
      return edit;

    if(ImGui::IsWindowAppearing())
      ImGui::SetKeyboardFocusHere();
    ui::search_filter(asset_filter_, "##search");
    auto shown = std::vector<std::size_t>{};
    for(auto index = std::size_t{}; index < asset_choices_.size(); ++index) {
      if(asset_filter_.PassFilter(asset_choices_[index].label.c_str()))
        shown.push_back(index);
    }
    ImGui::BeginDisabled(shown.empty());
    const auto select_shown = ImGui::Button("Select Shown");
    ImGui::SameLine();
    const auto clear_shown = ImGui::Button("Clear Shown");
    ImGui::EndDisabled();
    if(select_shown || clear_shown) {
      for(const auto index : shown)
        asset_choices_[index].included = select_shown;
    }
    if(ImGui::BeginChild("##choices",
                         ImVec2{0, -2 * ImGui::GetFrameHeightWithSpacing()},
                         ImGuiChildFlags_Borders)) {
      if(shown.empty())
        ImGui::TextDisabled(asset_choices_.empty() ? "No Assets available."
                                                   : "No Assets match.");
      auto clipper = ImGuiListClipper{};
      clipper.Begin(static_cast<int>(shown.size()));
      while(clipper.Step()) {
        for(auto row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
          const auto index = shown[row];
          auto& choice = asset_choices_[index];
          ImGui::PushID(static_cast<int>(index));
          ImGui::Checkbox(choice.label.c_str(), &choice.included);
          ImGui::PopID();
        }
      }
    }
    ImGui::EndChild();
    const auto selected =
     std::ranges::count(asset_choices_, true, &AssetChoice::included);
    ImGui::Text("%zu selected", static_cast<std::size_t>(selected));
    if(ImGui::Button("Apply")) {
      edit.emplace();
      for(const auto& choice : asset_choices_) {
        if(choice.row && !choice.included)
          edit->removed_rows.insert(*choice.row);
        else if(!choice.row && choice.included)
          edit->added_assets.push_back(choice.handle);
      }
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if(ImGui::Button("Cancel"))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return edit;
  }

  static auto render_asset_row(const WatchlistAssetReference& reference,
                               const WatchlistDraft& draft,
                               const ApplicationState& state,
                               bool can_move_up,
                               bool can_move_down) -> ui::ResourceRowAction
  {
    using ui::ResourceRowAction;
    const auto* asset =
     state.get_asset_if_present(draft.asset_handle(reference));
    if(const auto* name = std::get_if<std::string>(&reference);
       name && (!asset || *name != asset->name())) {
      ImGui::Text(
       "%s -> %s", name->c_str(), asset ? asset->name().c_str() : "Unresolved");
    } else {
      ImGui::TextUnformatted(asset ? asset->name().c_str() : "Missing Asset");
    }

    auto action = ResourceRowAction::None;
    ImGui::SameLine();
    ImGui::BeginDisabled(!can_move_up);
    if(ui::icon_button(PLUDUX_ICON_MOVE_UP "##up", "Move up"))
      action = ResourceRowAction::MoveUp;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!can_move_down);
    if(ui::icon_button(PLUDUX_ICON_MOVE_DOWN "##down", "Move down"))
      action = ResourceRowAction::MoveDown;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(ui::icon_button(PLUDUX_ICON_DELETE "##remove", "Remove from list"))
      action = ResourceRowAction::Delete;
    return action;
  }

  void render_initial_assets(WatchlistDraft& draft,
                             const ApplicationState& state)
  {
    if(!ImGui::CollapsingHeader("Initial Assets",
                                ImGuiTreeNodeFlags_DefaultOpen))
      return;
    auto& assets = draft.initial_assets;
    if(const auto edit = render_asset_picker(
        "Edit Initial Assets",
        draft,
        state,
        assets,
        [](const auto& reference) -> const auto& { return reference; },
        [](const auto&) { return true; })) {
      edit->apply_to(draft);
    }
    for(auto index = std::size_t{}; index < assets.size();) {
      ImGui::PushID(static_cast<int>(index));
      const auto action = render_asset_row(
       assets[index], draft, state, index > 0, index + 1 < assets.size());
      ImGui::PopID();
      if(action == ui::ResourceRowAction::MoveUp)
        std::swap(assets[index], assets[index - 1]);
      if(action == ui::ResourceRowAction::MoveDown)
        std::swap(assets[index], assets[index + 1]);
      if(action == ui::ResourceRowAction::Delete) {
        assets.erase(assets.begin() + static_cast<std::ptrdiff_t>(index));
      } else {
        ++index;
      }
    }
  }

  void render_change_list(WatchlistDateDraft& date,
                          backtest::WatchlistEventAction action,
                          const WatchlistDraft& draft,
                          const ApplicationState& state)
  {
    auto& changes = date.changes;
    if(const auto edit = render_asset_picker(
        action == backtest::WatchlistEventAction::Add ? "Edit Assets to Add"
                                                      : "Edit Assets to Remove",
        draft,
        state,
        changes,
        [](const auto& change) -> const auto& { return change.asset; },
        [action](const auto& change) { return change.action == action; })) {
      edit->apply_to(date, action);
    }
    auto previous = changes.end();
    auto removed = changes.end();
    for(auto change = changes.begin(); change != changes.end(); ++change) {
      if(change->action != action)
        continue;
      const auto next =
       std::find_if(change + 1, changes.end(), [action](const auto& row) {
         return row.action == action;
       });
      ImGui::PushID(static_cast<int>(change - changes.begin()));
      const auto edit = render_asset_row(change->asset,
                                         draft,
                                         state,
                                         previous != changes.end(),
                                         next != changes.end());
      ImGui::PopID();
      if(edit == ui::ResourceRowAction::MoveUp)
        std::swap(change->asset, previous->asset);
      if(edit == ui::ResourceRowAction::MoveDown)
        std::swap(change->asset, next->asset);
      if(edit == ui::ResourceRowAction::Delete)
        removed = change;
      previous = change;
    }
    if(removed != changes.end())
      changes.erase(removed);
  }

  void render_dates(WatchlistDraft& draft, const ApplicationState& state)
  {
    using backtest::WatchlistEventAction;
    ImGui::SeparatorText("Membership Events");
    auto& dates = draft.dates;
    for(auto index = std::size_t{}; index < dates.size();) {
      auto& date = dates[index];
      ImGui::PushID(static_cast<int>(index));
      const auto expanded =
       ImGui::TreeNodeEx("##date_group", ImGuiTreeNodeFlags_DefaultOpen);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(ImGui::CalcTextSize("0000-00-00").x +
                              2 * ImGui::GetStyle().FramePadding.x);
      ImGui::InputTextWithHint("##date", "YYYY-MM-DD", &date.date);
      ImGui::SameLine();
      const auto remove = ui::icon_button(PLUDUX_ICON_DELETE "##remove_date",
                                          "Delete membership date");
      if(expanded) {
        ImGui::PushID("add");
        ImGui::TextUnformatted("Add");
        ImGui::SameLine();
        render_change_list(date, WatchlistEventAction::Add, draft, state);
        ImGui::PopID();
        ImGui::PushID("remove");
        ImGui::TextUnformatted("Remove");
        ImGui::SameLine();
        render_change_list(date, WatchlistEventAction::Remove, draft, state);
        ImGui::PopID();
        ImGui::TreePop();
      }
      ImGui::PopID();
      ImGui::Separator();
      if(remove)
        dates.erase(dates.begin() + static_cast<std::ptrdiff_t>(index));
      else
        ++index;
    }
    if(ImGui::Button(PLUDUX_ICON_ADD " Add Date"))
      dates.emplace_back();
  }

  void render_editor(this WatchlistsWindow& self, WindowContext& context)
  {
    const auto& state = context.app_state();
    auto& draft = *self.editing_;
    const auto* heading = self.editing_handle_ ? "Edit Watchlist"
                          : draft.imported     ? "Import Watchlist"
                                               : "Add New Watchlist";
    ImGui::TextUnformatted(heading);
    ui::field_label("Name");
    ImGui::InputText("##watchlist_name", &draft.name);
    if(ImGui::BeginChild("##membership",
                         ImVec2(0, -3 * ImGui::GetFrameHeightWithSpacing()))) {
      if(draft.imported)
        self.render_resolution(draft, state);
      self.render_initial_assets(draft, state);
      self.render_dates(draft, state);
    }
    ImGui::EndChild();

    auto ready = std::optional<backtest::Watchlist>{};
    const auto validate = [&] {
      self.error_.clear();
      try {
        auto watchlist = make_watchlist(draft, state);
        watchlist.name(
         state.checked_resource_name<backtest::WatchlistStoreHandle>(
          watchlist.name(),
          self.editing_handle_.value_or(backtest::WatchlistStoreHandle{})));
        ready = std::move(watchlist);
      } catch(const std::invalid_argument& error) {
        self.error_ = error.what();
      }
    };
    if(draft.imported)
      validate();
    if(!self.error_.empty())
      ImGui::TextWrapped("%s", self.error_.c_str());
    ImGui::BeginDisabled(draft.imported && !ready);
    const auto save =
     ImGui::Button(self.editing_handle_ ? "Save Changes" : "Create Watchlist");
    ImGui::EndDisabled();
    ImGui::SameLine();
    const auto cancel = ImGui::Button("Cancel");
    if(cancel) {
      self.discard_draft();
    } else if(save) {
      if(!draft.imported)
        validate();
      if(!ready)
        return;
      if(self.editing_handle_) {
        const auto handle = *self.editing_handle_;
        context.push_edit(
         "Edit Watchlist",
         [handle, watchlist = std::move(*ready)](ApplicationState& s) {
           s.update_watchlist(handle, watchlist);
         });
      } else {
        context.push_edit(draft.imported ? "Import Watchlist" : "Add Watchlist",
                          [watchlist = std::move(*ready)](ApplicationState& s) {
                            s.add_watchlist(watchlist);
                          });
      }
      self.discard_draft();
    }
  }
};

} // namespace pludux::apps
