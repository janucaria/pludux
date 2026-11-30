module;

#include <algorithm>
#include <cstddef>
#include <ctime>
#include <format>
#include <limits>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "../ui/pludux_icons.hpp"

export module pludux.apps.backtest:windows.watchlists_window;

import pludux.backtest;
import :ui.widgets;
import :window_context;

export namespace pludux::apps {

class WatchlistsWindow {
public:
  void render(this WatchlistsWindow& self, WindowContext& context)
  {
    ImGui::Begin("Watchlists");
    if(self.editing_) {
      self.render_editor(context);
    } else {
      self.render_list(context);
    }
    ImGui::End();
  }

  void discard_draft(this WatchlistsWindow& self) noexcept
  {
    self.editing_.reset();
    self.editing_handle_.reset();
  }

private:
  struct EventDraft {
    std::string date;
    backtest::AssetStoreHandle asset_handle;
    backtest::WatchlistEventAction action{backtest::WatchlistEventAction::Add};
  };

  struct WatchlistDraft {
    std::string name;
    std::vector<backtest::AssetStoreHandle> initial_assets;
    std::vector<EventDraft> events;
    std::string error;
  };

  std::optional<backtest::WatchlistStoreHandle> editing_handle_;
  std::optional<WatchlistDraft> editing_;
  ImGuiTextFilter filter_;

  static auto event_date_text(double datetime) -> std::string
  {
    if(datetime >= static_cast<double>(std::numeric_limits<std::time_t>::min()) &&
       datetime < static_cast<double>(std::numeric_limits<std::time_t>::max())) {
      const auto timestamp = static_cast<std::time_t>(datetime);
      if(const auto* calendar = std::localtime(&timestamp)) {
        const auto date = std::format("{:04}-{:02}-{:02}",
                                      calendar->tm_year + 1900,
                                      calendar->tm_mon + 1,
                                      calendar->tm_mday);
        if(backtest::parse_candle_datetime(date) == datetime) {
          return date;
        }
      }
    }
    return std::format("{:.17g}", datetime);
  }

  void render_list(this WatchlistsWindow& self, WindowContext& context)
  {
    auto& state = context.app_state();
    if(ImGui::Button(PLUDUX_ICON_ADD " New Watchlist")) {
      self.editing_handle_.reset();
      self.editing_.emplace();
      return;
    }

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
        self.editing_handle_ = handle;
        auto& draft = self.editing_.emplace();
        draft.name = watchlist->name();
        draft.initial_assets = watchlist->asset_handles();
        for(const auto& event : watchlist->events()) {
          draft.events.push_back({event_date_text(event.datetime),
                                  event.asset_handle,
                                  event.action});
        }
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

  void render_editor(this WatchlistsWindow& self, WindowContext& context)
  {
    auto& state = context.app_state();
    auto& draft = *self.editing_;
    ImGui::TextUnformatted(self.editing_handle_ ? "Edit Watchlist"
                                                : "Add New Watchlist");
    ui::field_label("Name");
    ImGui::InputText("##watchlist_name", &draft.name);
    ImGui::SeparatorText("Initial Assets");

    auto& selected = draft.initial_assets;
    for(auto index = std::size_t{}; index < selected.size();) {
      const auto handle = selected[index];
      const auto* asset = state.get_asset_if_present(handle);
      ImGui::PushID(static_cast<int>(index));
      ImGui::TextUnformatted(asset ? asset->name().c_str() : "Missing Asset");
      ImGui::SameLine();
      ImGui::BeginDisabled(index == 0);
      if(ui::icon_button(PLUDUX_ICON_MOVE_UP "##up", "Move up")) {
        std::swap(selected[index], selected[index - 1]);
      }
      ImGui::EndDisabled();
      ImGui::SameLine();
      ImGui::BeginDisabled(index + 1 == selected.size());
      if(ui::icon_button(PLUDUX_ICON_MOVE_DOWN "##down", "Move down")) {
        std::swap(selected[index], selected[index + 1]);
      }
      ImGui::EndDisabled();
      ImGui::SameLine();
      const auto remove =
       ui::icon_button(PLUDUX_ICON_DELETE "##remove", "Remove");
      ImGui::PopID();
      if(remove) {
        selected.erase(selected.begin() + static_cast<std::ptrdiff_t>(index));
      } else {
        ++index;
      }
    }

    if(ImGui::BeginCombo("##add_watchlist_asset", "Add Asset...")) {
      for(const auto handle : state.get_asset_handles()) {
        if(std::ranges::find(selected, handle) != selected.end()) {
          continue;
        }
        const auto& asset = state.get_asset(handle);
        if(ImGui::Selectable(asset.name().c_str())) {
          selected.push_back(handle);
        }
      }
      ImGui::EndCombo();
    }
    ImGui::SeparatorText("Membership Events");
    self.render_events(state);
    if(!draft.error.empty()) {
      ImGui::TextWrapped("%s", draft.error.c_str());
    }

    ImGui::Spacing();
    if(ImGui::Button(self.editing_handle_ ? "Save Changes"
                                          : "Create Watchlist")) {
      try {
        auto events = std::vector<backtest::WatchlistEvent>{};
        events.reserve(draft.events.size());
        for(const auto& event : draft.events) {
          if(!event.asset_handle.valid()) {
            throw std::invalid_argument{"Select an Asset for each event"};
          }
          double datetime;
          try {
            datetime = backtest::parse_candle_datetime(event.date);
          } catch(const std::invalid_argument&) {
            throw std::invalid_argument{std::format(
             "Enter a valid date for event {} (YYYY-MM-DD)", events.size() + 1)};
          }
          events.push_back({datetime, event.asset_handle, event.action});
        }
        auto watchlist = backtest::Watchlist{
         draft.name, draft.initial_assets, std::move(events)};
        if(!context.prepare_resource_name<backtest::WatchlistStoreHandle>(
            watchlist, self.editing_handle_)) {
          return;
        }
        if(self.editing_handle_) {
          const auto handle = *self.editing_handle_;
          context.push_edit("Edit Watchlist",
                            [handle, watchlist](ApplicationState& s) {
                              s.update_watchlist(handle, watchlist);
                            });
        } else {
          context.push_edit("Add Watchlist", [watchlist](ApplicationState& s) {
            s.add_watchlist(watchlist);
          });
        }
        self.discard_draft();
      } catch(const std::invalid_argument& error) {
        draft.error = error.what();
      }
    }
    ImGui::SameLine();
    if(ImGui::Button("Cancel")) {
      self.discard_draft();
    }
  }

  void render_events(this WatchlistsWindow& self, const ApplicationState& state)
  {
    using backtest::WatchlistEventAction;
    auto& events = self.editing_->events;
    if(!events.empty() && ImGui::BeginTable(
                           "##events", 4, ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("Effective date");
      ImGui::TableSetupColumn("Action");
      ImGui::TableSetupColumn("Asset");
      ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableHeadersRow();
      for(auto index = std::size_t{}; index < events.size();) {
        auto& event = events[index];
        ImGui::PushID(static_cast<int>(index));
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##date", "YYYY-MM-DD", &event.date);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-1);
        auto action = event.action == WatchlistEventAction::Add ? 0 : 1;
        if(ImGui::Combo("##action", &action, "Add\0Remove\0")) {
          event.action = action == 0 ? WatchlistEventAction::Add
                                     : WatchlistEventAction::Remove;
        }
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-1);
        const auto* asset = state.get_asset_if_present(event.asset_handle);
        const auto* label = asset ? asset->name().c_str()
                                 : event.asset_handle.valid() ? "Missing Asset"
                                                              : "Select Asset";
        if(ImGui::BeginCombo("##asset", label)) {
          for(const auto handle : state.get_asset_handles()) {
            ImGui::PushID(static_cast<int>(handle.slot_index()));
            if(ImGui::Selectable(state.get_asset(handle).name().c_str(),
                                 event.asset_handle == handle)) {
              event.asset_handle = handle;
            }
            ImGui::PopID();
          }
          ImGui::EndCombo();
        }
        ImGui::TableNextColumn();
        const auto remove = ui::icon_button(PLUDUX_ICON_DELETE "##remove_event",
                                            "Delete event");
        ImGui::PopID();
        if(remove) {
          events.erase(events.begin() + static_cast<std::ptrdiff_t>(index));
        } else {
          ++index;
        }
      }
      ImGui::EndTable();
    }
    if(ImGui::Button(PLUDUX_ICON_ADD " Add Event")) {
      events.emplace_back();
    }
  }
};

} // namespace pludux::apps
