#pragma once

#include <cmath>

#include <imgui.h>
#include <imgui_internal.h>

namespace pludux::apps::ui {

class TouchHold {
public:
  bool update(bool hovered)
  {
    constexpr auto button = ImGuiMouseButton_Left;
    const auto& io = ImGui::GetIO();
    if(io.MouseSource != ImGuiMouseSource_TouchScreen || !hovered ||
       !ImGui::IsMouseDown(button) || ImGui::IsMouseDragging(button)) {
      pending_ = false;
      return false;
    }
    if(ImGui::IsMouseClicked(button)) {
      pending_ = true;
    }

    constexpr auto hold_seconds = 0.5f;
    if(pending_ && io.MouseDownDuration[button] >= hold_seconds) {
      pending_ = false;
      return true;
    }
    return false;
  }

private:
  bool pending_{};
};

class TouchScroll {
public:
  // Run after NewFrame, before widgets handle the current input.
  void update()
  {
    constexpr auto button = ImGuiMouseButton_Left;
    const auto& io = ImGui::GetIO();
    if(io.MouseSource != ImGuiMouseSource_TouchScreen || !io.MouseDown[button]) {
      window_id_ = 0;
      return;
    }

    if(ImGui::IsMouseClicked(button)) {
      auto* window = ImGui::GetCurrentContext()->HoveredWindow;
      const auto can_scroll = window && window->ScrollMax.y > 0.0f &&
                              window->InnerRect.Contains(io.MousePos) &&
                              ImGui::IsWindowContentHoverable(window) &&
                              !(window->Flags & ImGuiWindowFlags_NoScrollWithMouse);
      window_id_ = can_scroll ? window->ID : 0;
      last_y_ = io.MousePos.y;
      scrolling_ = false;
    }

    auto* window = ImGui::FindWindowByID(window_id_);
    if(!window) {
      return;
    }

    if(!scrolling_) {
      const auto displacement = ImGui::GetMouseDragDelta(button, 8.0f);
      if(std::abs(displacement.x) > std::abs(displacement.y)) {
        window_id_ = 0;
        return;
      }
      if(displacement.y == 0.0f) {
        return;
      }
      scrolling_ = true;
      // A swipe starting on a button or row must not activate it on release.
      ImGui::ClearActiveID();
      ImGui::SetKeyOwner(ImGuiKey_MouseLeft, window_id_,
                         ImGuiInputFlags_LockUntilRelease);
    }

    ImGui::SetScrollY(window, window->Scroll.y + last_y_ - io.MousePos.y);
    last_y_ = io.MousePos.y;
  }

private:
  ImGuiID window_id_{};
  float last_y_{};
  bool scrolling_{};
};

} // namespace pludux::apps::ui
