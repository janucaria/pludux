module;

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <stop_token>
#include <string>

#ifdef __EMSCRIPTEN__
#include "../emscripten_js_imports.hpp"
#else
#include <nfd.hpp>
#endif

#include "../ui/pludux_icons.hpp"

#include <imgui.h>
#include <imgui_internal.h>

export module pludux.apps.backtest:windows.dockspace_window;

import pludux.apps.backtest.application_state;
import pludux.apps.backtest.serialization;
import :window_context;

export namespace pludux::apps {

class DockspaceWindow {
public:
  void render(this DockspaceWindow& self, WindowContext& context)
  {
    const auto* viewport = ImGui::GetMainViewport();
    const auto window_flags =
     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
     ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;

    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{});
    ImGui::Begin("Pludux Workspace", nullptr, window_flags);
    ImGui::PopStyleVar(3);

    self.render_toolbar(context);
    constexpr auto workspace_gap = 2.0f;
    const auto current_y = ImGui::GetCursorPosY();
    const auto default_gap = ImGui::GetStyle().ItemSpacing.y;
    ImGui::SetCursorPosY(current_y - default_gap + workspace_gap);
    self.render_dockspace(ImGui::GetContentRegionAvail());

    ImGui::End();
    self.render_about_popup();
  }

  auto uses_single_pane(this const DockspaceWindow& self) -> bool
  {
    return self.single_pane_;
  }

private:
  bool open_about_popup_{false};
  bool layout_initialized_{false};
  bool single_pane_{false};

  static auto toolbar_label(const char* icon, const char* text, const char* id)
   -> std::string
  {
    return *text ? std::format("{} {}##{}", icon, text, id)
                 : std::format("{}##{}", icon, id);
  }

  void render_toolbar(this DockspaceWindow& self, WindowContext& context)
  {
    const auto toolbar_padding = ImVec2{12.0f, 8.0f};
    const auto toolbar_height =
     ImGui::GetFrameHeight() + (2.0f * toolbar_padding.y);

    ImGui::PushStyleColor(ImGuiCol_ChildBg,
                          ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    ImGui::PushStyleColor(ImGuiCol_Border,
                          ImGui::GetStyleColorVec4(ImGuiCol_Separator));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, toolbar_padding);
    ImGui::BeginChild(
     "Workspace Toolbar",
     ImVec2{0.0f, toolbar_height},
     ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const auto compact = ImGui::GetContentRegionAvail().x < 520.0f;
    if(!compact) {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(PLUDUX_ICON_CATEGORY_PRICE_VOLUME
                             "  Pludux Backtest");
      ImGui::SameLine(0.0f, 18.0f);
    }

    if(ImGui::Button(
        toolbar_label(PLUDUX_ICON_IMPORT, compact ? "" : "Open", "open")
         .c_str())) {
      self.open_application(context);
    }
    if(compact) {
      ImGui::SetItemTooltip("Open");
    }
    ImGui::SameLine();
    if(ImGui::Button(
        toolbar_label(PLUDUX_ICON_SAVE, compact ? "" : "Save", "save")
         .c_str())) {
      self.save_application(context);
    }
    if(compact) {
      ImGui::SetItemTooltip("Save");
    }

    ImGui::SameLine(0.0f, 18.0f);
    ImGui::BeginDisabled(!context.has_undo());
    if(ImGui::Button(
        toolbar_label(PLUDUX_ICON_UNDO, compact ? "" : "Undo", "undo")
         .c_str())) {
      context.push_undo();
    }
    if(ImGui::IsItemHovered() && context.undo_label()) {
      ImGui::SetTooltip("Undo %s", context.undo_label()->c_str());
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(!context.has_redo());
    if(ImGui::Button(
        toolbar_label(PLUDUX_ICON_REDO, compact ? "" : "Redo", "redo")
         .c_str())) {
      context.push_redo();
    }
    if(ImGui::IsItemHovered() && context.redo_label()) {
      ImGui::SetTooltip("Redo %s", context.redo_label()->c_str());
    }
    ImGui::EndDisabled();

    const auto about_label =
     toolbar_label(PLUDUX_ICON_INFO, compact ? "" : "About", "about");
    const auto about_width =
     ImGui::CalcTextSize(about_label.c_str(), nullptr, true).x +
     (2.0f * ImGui::GetStyle().FramePadding.x);
    ImGui::SameLine();
    const auto about_x =
     ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - about_width;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), about_x));
    if(ImGui::Button(about_label.c_str())) {
      self.open_about_popup_ = true;
    }
    if(compact) {
      ImGui::SetItemTooltip("About");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
  }

  void render_dockspace(this DockspaceWindow& self, ImVec2 size)
  {
    static constexpr auto dockspace_flags = ImGuiDockNodeFlags_None;
    const auto dockspace_id = ImGui::GetID("MainDockSpace");
    ImGui::DockSpace(dockspace_id, size, dockspace_flags);

    if(self.layout_initialized_) {
      return;
    }
    self.layout_initialized_ = true;
    self.single_pane_ = size.x < 640.0f;
    ImGui::DockBuilderRemoveNode(dockspace_id);
    ImGui::DockBuilderAddNode(dockspace_id,
                              dockspace_flags | ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace_id, size);

    auto chart_dock = dockspace_id;
    auto overview_dock = dockspace_id;
    auto trades_dock = dockspace_id;
    auto resources_dock = dockspace_id;
    if(!self.single_pane_) {
      overview_dock = ImGui::DockBuilderSplitNode(
       chart_dock, ImGuiDir_Right, 0.3f, nullptr, &chart_dock);
      trades_dock = ImGui::DockBuilderSplitNode(
       chart_dock, ImGuiDir_Down, 0.3f, nullptr, &chart_dock);
      resources_dock = ImGui::DockBuilderSplitNode(
       overview_dock, ImGuiDir_Down, 0.5f, nullptr, &overview_dock);
    }

    ImGui::DockBuilderDockWindow("Chart", chart_dock);
    ImGui::DockBuilderDockWindow("Trades", trades_dock);
    ImGui::DockBuilderDockWindow("Events", trades_dock);
    ImGui::DockBuilderDockWindow("Overview", overview_dock);
    for(const auto* window : {"Portfolios",
                              "Markets",
                              "Brokers",
                              "Systems",
                              "Profiles",
                              "Strategies",
                              "Watchlists",
                              "Calls",
                              "Assets"}) {
      ImGui::DockBuilderDockWindow(window, resources_dock);
    }
    ImGui::DockBuilderFinish(dockspace_id);
  }

  void open_application(this DockspaceWindow&, WindowContext& context)
  {
#ifdef __EMSCRIPTEN__
    context.request_discard_all_drafts();
    using Callback = std::function<void(const std::string&, WindowContext&)>;
    static const auto callback = Callback{
     [](const std::string& file_data, WindowContext& callback_context) {
       callback_context.replace_application_state([file_data] {
         auto in_stream = std::istringstream{file_data};
         if(!in_stream.good()) {
           throw std::runtime_error("Failed to open data stream for reading.");
         }
         return load_application_state_json(in_stream);
       });
     }};
    pludux_js_open_single_text_file(".pludux", &callback, &context);
#else
    auto nfd_guard = NFD::Guard{};
    auto in_path = NFD::UniquePath{};
    const auto filter_item =
     std::array<nfdfilteritem_t, 1>{{"Pludux Files", "pludux"}};
    const auto result =
     NFD::OpenDialog(in_path, filter_item.data(), filter_item.size());
    if(result == NFD_OKAY) {
      context.request_discard_all_drafts();
      const auto selected_path = std::string{in_path.get()};
      context.replace_application_state([selected_path] {
        auto in_stream = std::ifstream{selected_path};
        if(!in_stream.is_open()) {
          throw std::runtime_error(
           std::format("Failed to open '{}' for reading.", selected_path));
        }
        return load_application_state_json(in_stream);
      });
    } else if(result == NFD_ERROR) {
      throw std::runtime_error(
       std::format("Error '{}': {}", "Open", NFD::GetError()));
    }
#endif
  }

  void save_application(this DockspaceWindow& self, WindowContext& context)
  {
    if(!self.single_pane_) {
      context.update_imgui_ini_settings();
    }
    auto out_stream = std::ostringstream{};
    save_application_state_json(out_stream, context.app_state());
    const auto content = out_stream.str();
    const auto file_name =
     "pludux-backtest-" + std::to_string(std::time(nullptr)) + ".pludux";
#ifdef __EMSCRIPTEN__
    pludux_js_save_file(file_name.c_str(), content.c_str(), "application/json");
#else
    auto nfd_guard = NFD::Guard{};
    auto out_path = NFD::UniquePath{};
    const auto filter_item =
     std::array<nfdfilteritem_t, 1>{{"Pludux Files", "pludux"}};
    const auto result =
     NFD::SaveDialog(out_path, filter_item.data(), filter_item.size());
    if(result == NFD_OKAY) {
      const auto saved_path = std::string{out_path.get()};
      auto file = std::ofstream{saved_path};
      if(!file.is_open()) {
        throw std::runtime_error(
         std::format("Failed to open '{}' for writing.", saved_path));
      }
      file << content;
    } else if(result == NFD_ERROR) {
      throw std::runtime_error(
       std::format("Error '{}': {}", "Save", NFD::GetError()));
    }
#endif
  }

  void render_about_popup(this DockspaceWindow& self)
  {
    if(self.open_about_popup_) {
      ImGui::OpenPopup("About");
    }

    const auto* viewport = ImGui::GetMainViewport();
    const auto popup_width = std::min(480.0f, viewport->WorkSize.x - 40.0f);
    const auto popup_center =
     ImVec2{viewport->WorkPos.x + (viewport->WorkSize.x * 0.5f),
            viewport->WorkPos.y + (viewport->WorkSize.y * 0.5f)};
    ImGui::SetNextWindowPos(
     popup_center, ImGuiCond_Appearing, ImVec2{0.5f, 0.5f});
    ImGui::SetNextWindowSizeConstraints(
     ImVec2{popup_width, 0.0f},
     ImVec2{popup_width, viewport->WorkSize.y - 40.0f});

    if(ImGui::BeginPopupModal(
        "About", &self.open_about_popup_, ImGuiWindowFlags_AlwaysAutoResize)) {
      ImGui::TextUnformatted("Pludux Backtest");
      ImGui::Separator();
      ImGui::Text("Version: %s", PLUDUX_VERSION);
      ImGui::TextWrapped("Source: %s", PLUDUX_SOURCE_CODE_URL);

#ifdef __EMSCRIPTEN__
      pludux_js_set_body_cursor(ImGui::IsItemHovered());
      if(ImGui::IsItemClicked()) {
        ImGui::CloseCurrentPopup();
        pludux_js_open_url(PLUDUX_SOURCE_CODE_URL);
      }
#endif
      ImGui::TextWrapped("AGPL licensed. Copyright (c) 2026 Januar Andaria.");
      ImGui::TextWrapped("Full licence text included in the LICENSE.txt file.");
      if(ImGui::Button("Close")) {
        self.open_about_popup_ = false;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
  }
};

} // namespace pludux::apps
