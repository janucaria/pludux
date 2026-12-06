module;

#include <imgui.h>
#include <implot.h>

export module pludux.apps.backtest:ui.theme;

export namespace pludux::apps::ui {

void apply_dark_theme(bool touch_input_enabled)
{
  ImGui::StyleColorsDark();
  ImPlot::StyleColorsDark();

  auto& style = ImGui::GetStyle();
  style.WindowRounding = 6.0f;
  style.ChildRounding = 6.0f;
  style.FrameRounding = 5.0f;
  style.PopupRounding = 6.0f;
  style.ScrollbarRounding = 8.0f;
  style.GrabRounding = 5.0f;
  style.FramePadding =
   touch_input_enabled ? ImVec2{10.0f, 10.0f} : ImVec2{8.0f, 5.0f};
  style.ItemSpacing = ImVec2{8.0f, touch_input_enabled ? 8.0f : 6.0f};
  if(touch_input_enabled) {
    style.ScrollbarSize = 20.0f;
  }
  style.TouchExtraPadding = ImVec2{};
  style.FontScaleMain = 1.0f;
}

} // namespace pludux::apps::ui
