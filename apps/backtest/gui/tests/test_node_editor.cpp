module;

#define IMGUI_DEFINE_MATH_OPERATORS
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <functional>
#include <list>
#include <string>
#include <unordered_map>

#include "../src/ui/pludux_icons.hpp"
#include "../src/ui/touch_gestures.hpp"

export module pludux.apps.backtest;

import :ui.node_editor;
import :ui.widgets;
import :window_context;
import :windows.portfolios_window;
import pludux.apps.backtest.application_state;
import pludux.apps.backtest.command_executor;
import pludux.apps.backtest.portfolio_strategy_selections;
import pludux.backtest;

namespace {

using namespace pludux;
using namespace pludux::backtest;
namespace ui = pludux::apps::ui;

TEST(PortfoliosWindow, HiddenWindowPreservesSingleAssetScope)
{
  auto state = apps::ApplicationState{};
  state.add_asset(Asset{"Asset"});
  state.add_profile(Profile{});
  state.add_strategy(Strategy{});
  const auto asset = state.get_asset_handles().front();
  const auto watchlist = state.add_watchlist(Watchlist{"List", {asset}});
  ASSERT_TRUE(watchlist);
  const auto system = state.add_system(
   System{"System",
          *watchlist,
          state.get_profile_handles().front(),
          {},
          StrategySetup{state.get_strategy_handles().front()}});
  ASSERT_TRUE(system);
  const auto portfolio = state.add_portfolio(
   Portfolio{"Portfolio", 1'000.0, {}, {}, 10, 10, {}, {*system}});
  ASSERT_TRUE(portfolio);
  const auto child = apps::PortfolioStrategyKey{{*system, asset}, 0};

  auto alerts = std::list<std::string>{};
  auto executor = apps::CommandExecutor{};
  auto discard_drafts = false;
  auto context =
   apps::WindowContext{state, alerts, executor, discard_drafts, {}};
  auto window = apps::PortfoliosWindow{};

  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2{800.0f, 600.0f};
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  ImGui::NewFrame();
  ImGui::SetNextWindowSize(ImVec2{600.0f, 450.0f});
  window.render(context);
  ImGui::Render();

  EXPECT_TRUE(state.select_portfolio_strategy(*portfolio, child));
  ImGui::NewFrame();
  ImGui::SetNextWindowCollapsed(true);
  window.render(context);
  ImGui::Render();
  ImGui::DestroyContext();

  EXPECT_EQ(executor.execute(state), apps::ExecutionEffect::None);
  EXPECT_EQ(state.selected_portfolio_strategy(), child);
}

struct Widget {
  ImRect bounds;
  ImGuiWindow* window;
};

std::unordered_map<ImGuiID, Widget> widgets;
std::unordered_map<std::string, ImGuiID> labels;

class NodeEditorTest : public testing::Test {
protected:
  void SetUp() override
  {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2{380.0f, 500.0f};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ImGui::GetCurrentContext()->TestEngineHookItems = true;
  }

  void TearDown() override
  {
    ui::set_touch_input_enabled(false);
    ImGui::DestroyContext();
  }

  auto frame(this NodeEditorTest& self) -> bool
  {
    widgets.clear();
    labels.clear();
    ImGui::NewFrame();
    self.touch_scroll_.update();
    ImGui::SetNextWindowPos(ImVec2{0.0f, 0.0f});
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Node editor", nullptr, ImGuiWindowFlags_NoTitleBar);
    if(self.touch_) {
      ImGui::SetCursorPosY(360.0f);
      ImGui::PushID("##node_type");
      self.root_picker_ = ImGui::GetID("###node_picker_button");
      ImGui::PopID();
    } else {
      self.root_picker_ = ImGui::GetID("##node_type");
    }
    const auto changed = self.render_();
    ImGui::End();
    ImGui::Render();
    return changed;
  }

  auto tap(this NodeEditorTest& self, ImGuiID id) -> bool
  {
    const auto widget = widgets.find(id);
    if(widget == widgets.end()) {
      ADD_FAILURE() << "Item was not rendered";
      return false;
    }
    const auto point = widget->second.bounds.GetCenter();
    auto& io = ImGui::GetIO();
    io.AddMousePosEvent(point.x, point.y);
    self.frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    const auto pressed = self.frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    return self.frame() || pressed;
  }

  void search(this NodeEditorTest& self, const char* query)
  {
    EXPECT_FALSE(self.tap(self.root_picker_));
    EXPECT_FALSE(self.frame());
    self.type_query(query);
  }

  void type_query(this NodeEditorTest& self, const char* query)
  {
    const auto field = self.find("##filter");
    EXPECT_FALSE(self.tap(field));
    EXPECT_EQ(ImGui::GetActiveID(), field);
    ImGui::GetIO().AddInputCharactersUTF8(query);
    EXPECT_FALSE(self.frame());
    EXPECT_FALSE(self.frame());
  }

  auto find(this NodeEditorTest&, const char* label) -> ImGuiID
  {
    const auto widget = labels.find(label);
    if(widget == labels.end()) {
      auto visible = std::string{};
      for(const auto& [name, id] : labels) {
        if(widgets.contains(id)) {
          visible += name + " ";
        }
      }
      ADD_FAILURE() << "No item with label " << label
                    << ". Visible items: " << visible;
      return 0;
    }
    return widget->second;
  }

  std::function<bool()> render_;
  ImGuiID root_picker_{};
  bool touch_{};
  ui::TouchScroll touch_scroll_;
};

TEST_F(NodeEditorTest, StrategyComparisonCarriesBothOperandsToCrossover)
{
  auto target = StrategyNode{CloseNode{}};
  auto threshold = StrategyNode{SmaNode<BacktestMethodContext>{OpenNode{}, 23}};
  auto expression =
   StrategyNode{LessThanNode<BacktestMethodContext>{target, threshold}};
  render_ = [&] {
    return ui::render_node(expression, {}, {}, ui::NodeField::Condition, {});
  };

  EXPECT_FALSE(frame());
  search("Crossover");
  EXPECT_TRUE(tap(find("Crossover")));
  const auto* crossing =
   node_cast<CrossoverNode<BacktestMethodContext>>(expression);
  ASSERT_NE(crossing, nullptr);
  EXPECT_EQ(crossing->source(), target);
  EXPECT_EQ(crossing->reference(), threshold);
  EXPECT_FALSE(frame());
}

TEST_F(NodeEditorTest, StrategyNoneOfCarriesExistingConditions)
{
  using Context = BacktestMethodContext;
  const auto first = StrategyNode{FalseNode{}};
  const auto second = StrategyNode{TrueNode{}};
  auto expression = StrategyNode{AnyOfNode<Context>{first, second}};
  render_ = [&] {
    return ui::render_node(expression, {}, {}, ui::NodeField::Condition, {});
  };

  EXPECT_FALSE(frame());
  search("None Of");
  EXPECT_TRUE(tap(find("None Of")));
  const auto* group = node_cast<NoneOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  ASSERT_EQ(group->conditions().size(), 2U);
  EXPECT_EQ(group->conditions()[0], first);
  EXPECT_EQ(group->conditions()[1], second);
  EXPECT_FALSE(frame());
}

TEST_F(NodeEditorTest, AtLeastNOfKeepsThresholdWhenAddingConditions)
{
  using Context = BacktestMethodContext;
  const auto child = StrategyNode{TrueNode{}};
  auto expression = StrategyNode{AnyOfNode<Context>{child}};
  render_ = [&] {
    return ui::render_node(expression, {}, {}, ui::NodeField::Condition, {});
  };

  EXPECT_FALSE(frame());
  search("At Least N Of");
  EXPECT_TRUE(tap(find("At Least N Of")));
  const auto* group = node_cast<AtLeastNOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  ASSERT_EQ(group->conditions().size(), 1U);
  EXPECT_EQ(group->conditions().front(), child);
  EXPECT_EQ(group->minimum(), 1U);

  expression = AtLeastNOfNode<Context>{2, {child}};
  EXPECT_FALSE(frame());
  EXPECT_TRUE(tap(find(PLUDUX_ICON_ADD " Add Condition")));
  group = node_cast<AtLeastNOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  EXPECT_EQ(group->minimum(), 2U);
  EXPECT_EQ(group->conditions().size(), 2U);
}

TEST_F(NodeEditorTest, AtMostNOfKeepsThresholdWhenAddingConditions)
{
  using Context = BacktestMethodContext;
  const auto child = StrategyNode{TrueNode{}};
  auto expression = StrategyNode{AnyOfNode<Context>{child}};
  render_ = [&] {
    return ui::render_node(expression, {}, {}, ui::NodeField::Condition, {});
  };

  EXPECT_FALSE(frame());
  search("At Most N Of");
  EXPECT_TRUE(tap(find("At Most N Of")));
  const auto* group = node_cast<AtMostNOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  ASSERT_EQ(group->conditions().size(), 1U);
  EXPECT_EQ(group->conditions().front(), child);
  EXPECT_EQ(group->maximum(), 1U);

  expression = AtMostNOfNode<Context>{0, {child}};
  EXPECT_FALSE(frame());
  EXPECT_TRUE(tap(find(PLUDUX_ICON_ADD " Add Condition")));
  group = node_cast<AtMostNOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  EXPECT_EQ(group->maximum(), 0U);
  EXPECT_EQ(group->conditions().size(), 2U);
}

TEST_F(NodeEditorTest, ExactlyNOfKeepsThresholdWhenAddingConditions)
{
  using Context = BacktestMethodContext;
  const auto child = StrategyNode{TrueNode{}};
  auto expression = StrategyNode{AnyOfNode<Context>{child}};
  render_ = [&] {
    return ui::render_node(expression, {}, {}, ui::NodeField::Condition, {});
  };

  EXPECT_FALSE(frame());
  search("Exactly N Of");
  EXPECT_TRUE(tap(find("Exactly N Of")));
  const auto* group = node_cast<ExactlyNOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  ASSERT_EQ(group->conditions().size(), 1U);
  EXPECT_EQ(group->conditions().front(), child);
  EXPECT_EQ(group->count(), 1U);

  expression = ExactlyNOfNode<Context>{2, {child}};
  EXPECT_FALSE(frame());
  EXPECT_TRUE(tap(find(PLUDUX_ICON_ADD " Add Condition")));
  group = node_cast<ExactlyNOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  EXPECT_EQ(group->count(), 2U);
  EXPECT_EQ(group->conditions().size(), 2U);
}

TEST_F(NodeEditorTest, OneOfCarriesExistingConditions)
{
  using Context = BacktestMethodContext;
  const auto child = StrategyNode{TrueNode{}};
  auto expression = StrategyNode{ExactlyNOfNode<Context>{2, {child}}};
  render_ = [&] {
    return ui::render_node(expression, {}, {}, ui::NodeField::Condition, {});
  };

  EXPECT_FALSE(frame());
  search("One Of");
  EXPECT_TRUE(tap(find("One Of")));
  const auto* group = node_cast<OneOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  ASSERT_EQ(group->conditions().size(), 1U);
  EXPECT_EQ(group->conditions().front(), child);

  EXPECT_TRUE(tap(find(PLUDUX_ICON_ADD " Add Condition")));
  group = node_cast<OneOfNode<Context>>(expression);
  ASSERT_NE(group, nullptr);
  EXPECT_EQ(group->conditions().size(), 2U);
}

TEST_F(NodeEditorTest, PortfolioArithmeticCarriesBothOperands)
{
  auto left = ComparatorNode{RequestedOrderPriceNode{}};
  auto right = ComparatorNode{ValueNode{7.0}};
  auto expression =
   ComparatorNode{AddNode<RequestedOrderMethodContext>{left, right}};
  render_ = [&] { return ui::render_node(expression); };

  EXPECT_FALSE(frame());
  search("Division");
  EXPECT_TRUE(tap(find("Division")));
  const auto* division =
   node_cast<DivideNode<RequestedOrderMethodContext>>(expression);
  ASSERT_NE(division, nullptr);
  EXPECT_EQ(division->left(), left);
  EXPECT_EQ(division->right(), right);
  EXPECT_FALSE(frame());
}

TEST_F(NodeEditorTest, TouchPickerSupportsScrollingAndKeyboardResize)
{
  using EntryNode = ErasedNode<EntryFilterMethodContext>;
  const auto left = EntryNode{EquityNode{}};
  const auto right = EntryNode{ValueNode{42.0}};
  auto expression =
   EntryNode{LessThanNode<EntryFilterMethodContext>{left, right}};
  const auto original = expression;
  render_ = [&] { return ui::render_node(expression); };
  touch_ = true;
  ui::set_touch_input_enabled(touch_);
  ImGui::GetIO().AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  ImGui::GetStyle().FramePadding = ImVec2{10.0f, 10.0f};

  EXPECT_FALSE(frame());
  EXPECT_FALSE(tap(root_picker_));
  EXPECT_FALSE(frame());
  const auto id = find("Never");
  ASSERT_TRUE(widgets.contains(id));
  const auto widget = widgets.at(id);
  const auto point = widget.bounds.GetCenter();
  auto& io = ImGui::GetIO();
  io.AddMousePosEvent(point.x, point.y);
  frame();
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  EXPECT_FALSE(frame());
  io.AddMousePosEvent(point.x, point.y - 12.0f);
  EXPECT_FALSE(frame());
  const auto first_scroll_y = widget.window->Scroll.y;
  EXPECT_GT(first_scroll_y, 0.0f);
  io.AddMousePosEvent(point.x, point.y - 24.0f);
  EXPECT_FALSE(frame());
  EXPECT_GT(widget.window->Scroll.y, first_scroll_y);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  EXPECT_FALSE(frame());
  EXPECT_GT(widget.window->Scroll.y, 0.0f);
  EXPECT_EQ(expression, original);

  type_query("Not equal");
  io.DisplaySize.y = 220.0f;
  EXPECT_FALSE(frame());
  EXPECT_FALSE(frame());
  EXPECT_EQ(ImGui::GetActiveID(), find("##filter"));
  EXPECT_TRUE(tap(find("Not equal")));
  const auto* comparison =
   node_cast<NotEqualNode<EntryFilterMethodContext>>(expression);
  ASSERT_NE(comparison, nullptr);
  EXPECT_EQ(comparison->target(), left);
  EXPECT_EQ(comparison->threshold(), right);
}

TEST_F(NodeEditorTest, TouchHoldFiresOnceAndIgnoresTapsAndDrags)
{
  auto hold = ui::TouchHold{};
  render_ = [&] { return hold.update(true); };
  auto& io = ImGui::GetIO();
  io.DeltaTime = 0.2f;
  io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  io.AddMousePosEvent(50.0f, 50.0f);
  EXPECT_FALSE(frame());

  constexpr auto button = ImGuiMouseButton_Left;
  io.AddMouseButtonEvent(button, true);
  EXPECT_FALSE(frame());
  io.AddMouseButtonEvent(button, false);
  EXPECT_FALSE(frame());

  io.AddMouseButtonEvent(button, true);
  EXPECT_FALSE(frame());
  io.AddMousePosEvent(80.0f, 50.0f);
  for(auto index = 0; index < 4; ++index) {
    EXPECT_FALSE(frame());
  }
  io.AddMouseButtonEvent(button, false);
  EXPECT_FALSE(frame());

  io.AddMouseButtonEvent(button, true);
  EXPECT_FALSE(frame());
  EXPECT_FALSE(frame());
  EXPECT_FALSE(frame());
  EXPECT_TRUE(frame());
  EXPECT_FALSE(frame());
  io.AddMouseButtonEvent(button, false);
  EXPECT_FALSE(frame());
}

} // namespace

extern "C++" {

void ImGuiTestEngineHook_ItemAdd(ImGuiContext* context,
                                 ImGuiID id,
                                 const ImRect& bounds,
                                 const ImGuiLastItemData*)
{
  if(id != 0) {
    widgets.insert_or_assign(id, Widget{bounds, context->CurrentWindow});
  }
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext*,
                                  ImGuiID id,
                                  const char* label,
                                  ImGuiItemStatusFlags)
{
  labels.insert_or_assign(label, id);
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...)
{
}

auto ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) -> const char*
{
  return nullptr;
}
}
