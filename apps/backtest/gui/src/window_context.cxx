module;

#include <format>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

export module pludux.apps.backtest:window_context;

import pludux.backtest;
import pludux.apps.backtest.application_state;
import :actions;
import :backtest_execution_status;
import pludux.apps.backtest.command_executor;

export namespace pludux::apps {

class WindowContext {
public:
  WindowContext(
   ApplicationState& app_state,
   std::list<std::string>& alert_messages,
   CommandExecutor& command_executor,
   bool& discard_all_drafts_requested,
   std::function<const BacktestExecutionStatus*(
    const backtest::PortfolioStoreHandle&)> backtest_execution_status_lookup)
  : app_state_{app_state}
  , alert_messages_{alert_messages}
  , command_executor_{command_executor}
  , discard_all_drafts_requested_{discard_all_drafts_requested}
  , backtest_execution_status_lookup_{
     std::move(backtest_execution_status_lookup)}
  {
  }

  auto app_state(this const WindowContext& self) noexcept
   -> const ApplicationState&
  {
    return self.app_state_;
  }

  template<typename TAppAction>
  void push_edit(this WindowContext& self,
                 std::string label,
                 TAppAction action,
                 std::optional<std::string> merge_key = std::nullopt)
  {
    self.command_executor_.push(
     EditCommand{std::move(label), std::move(action), std::move(merge_key)});
  }

  template<typename TAppAction>
  void push_view_action(this WindowContext& self, TAppAction action)
  {
    self.command_executor_.push(ViewCommand{std::move(action)});
  }

  template<typename TLoader>
  void replace_application_state(this WindowContext& self, TLoader loader)
  {
    self.command_executor_.push(ReplaceApplicationCommand{std::move(loader)});
  }

  void update_imgui_ini_settings(this WindowContext& self)
  {
    auto ini_size = std::size_t{0};
    const auto ini_data = ImGui::SaveIniSettingsToMemory(&ini_size);
    self.app_state_.imgui_ini_settings(std::string(ini_data, ini_size));
  }

  void request_discard_all_drafts(this WindowContext& self) noexcept
  {
    self.discard_all_drafts_requested_ = true;
  }

  void alert(this WindowContext& self, std::string alert_message)
  {
    self.alert_messages_.push_back(std::move(alert_message));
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

  template<typename Handle, typename Resource>
  bool prepare_resource_name(this WindowContext& self,
                             Resource& resource,
                             std::optional<Handle> current = std::nullopt)
  {
    try {
      resource.name(self.app_state_.checked_resource_name<Handle>(
       resource.name(), current.value_or(Handle{})));
      return true;
    } catch(const std::invalid_argument& error) {
      self.alert(error.what());
      return false;
    }
  }

  static auto
  resource_label(std::string_view name,
                 const std::set<std::string, std::less<>>& duplicates)
   -> std::string
  {
    const auto key = backtest::Workspace::resource_name_key(name);
    auto label = std::string{name.empty() ? key : name};
    if(duplicates.contains(key)) {
      label += " (Duplicate name)";
    }
    return label;
  }

  void push_undo(this WindowContext& self)
  {
    self.command_executor_.push(UndoCommand{});
  }

  auto has_undo(this const WindowContext& self) -> bool
  {
    return self.command_executor_.can_undo();
  }

  auto undo_label(this const WindowContext& self) noexcept -> const std::string*
  {
    return self.command_executor_.undo_label();
  }

  void push_redo(this WindowContext& self)
  {
    self.command_executor_.push(RedoCommand{});
  }

  auto has_redo(this const WindowContext& self) -> bool
  {
    return self.command_executor_.can_redo();
  }

  auto redo_label(this const WindowContext& self) noexcept -> const std::string*
  {
    return self.command_executor_.redo_label();
  }

  auto backtest_execution_status(
   this const WindowContext& self,
   const backtest::PortfolioStoreHandle& handle) noexcept
   -> const BacktestExecutionStatus*
  {
    return self.backtest_execution_status_lookup_(handle);
  }

private:
  ApplicationState& app_state_;
  std::list<std::string>& alert_messages_;
  CommandExecutor& command_executor_;
  bool& discard_all_drafts_requested_;
  std::function<const BacktestExecutionStatus*(
   const backtest::PortfolioStoreHandle&)>
   backtest_execution_status_lookup_;
};

} // namespace pludux::apps
