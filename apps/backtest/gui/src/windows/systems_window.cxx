module;

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

#include "../ui/pludux_icons.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

export module pludux.apps.backtest:windows.systems_window;

import pludux.backtest;
import :window_context;
import :condition_node_editor;
import pludux;
import :ui.widgets;

export namespace pludux::apps {

class SystemsWindow {
public:
  void render(this SystemsWindow& self, WindowContext& context)
  {
    ImGui::Begin("Systems");
    if(self.editing_) {
      self.render_editor(context);
    } else {
      self.render_list(context);
    }
    ImGui::End();
  }

  void discard_draft(this SystemsWindow& self) noexcept
  {
    self.reset();
  }

private:
  std::optional<backtest::SystemStoreHandle> editing_handle_;
  std::shared_ptr<backtest::System> editing_;
  ImGuiTextFilter filter_;
  std::string configuration_error_;

  void render_list(this SystemsWindow& self, WindowContext& context)
  {
    const auto& state = context.app_state();
    const auto& handles = state.get_system_handles();
    const auto duplicates =
     state.duplicate_resource_names<backtest::SystemStoreHandle>();
    if(ImGui::Button(PLUDUX_ICON_ADD " New System")) {
      self.editing_handle_.reset();
      self.editing_ = std::make_shared<backtest::System>();
      self.assign_defaults(state, *self.editing_);
    }
    ImGui::Spacing();
    ui::search_filter(self.filter_, "##systems_search");
    ImGui::BeginChild("systems");
    auto visible = std::size_t{};
    for(auto index = std::size_t{}; index < handles.size(); ++index) {
      const auto handle = handles[index];
      const auto& system = state.get_system(handle);
      if(!self.filter_.PassFilter(system.name().c_str()))
        continue;
      ++visible;
      ImGui::PushID(static_cast<int>(index));
      const auto label =
       WindowContext::resource_label(system.name(), duplicates);
      const auto action =
       ui::resource_row(label.c_str(),
                        state.selected_system_handle() == handle,
                        index,
                        handles.size());
      if(action == ui::ResourceRowAction::Select) {
        context.push_view_action([handle](ApplicationState& candidate) {
          candidate.select_system(handle);
        });
      } else if(action == ui::ResourceRowAction::Edit) {
        self.editing_handle_ = handle;
        self.editing_ = std::make_shared<backtest::System>(system);
        self.configuration_error_.clear();
      } else if(action == ui::ResourceRowAction::Duplicate) {
        context.push_edit("Duplicate System",
                          [handle](ApplicationState& candidate) {
                            auto copy = candidate.get_system(handle);
                            copy.name(
                             candidate
                              .copy_resource_name<backtest::SystemStoreHandle>(
                               copy.name()));
                            candidate.add_system(std::move(copy));
                          });
      } else if(action == ui::ResourceRowAction::MoveUp) {
        context.push_edit("Move System Up",
                          [index](ApplicationState& candidate) {
                            candidate.reorder_list_system(index, index - 1);
                          });
      } else if(action == ui::ResourceRowAction::MoveDown) {
        context.push_edit("Move System Down",
                          [index](ApplicationState& candidate) {
                            candidate.reorder_list_system(index, index + 1);
                          });
      } else if(action == ui::ResourceRowAction::Delete) {
        context.push_edit("Delete System",
                          [handle](ApplicationState& candidate) {
                            candidate.remove_system(handle);
                          });
      }
      ImGui::PopID();
    }
    if(handles.empty()) {
      ImGui::TextDisabled("No systems yet. Create one to get started.");
    } else if(visible == 0) {
      ImGui::TextDisabled("No systems match this search.");
    }
    ImGui::EndChild();
  }

  void assign_defaults(this SystemsWindow&,
                       const ApplicationState& state,
                       backtest::System& system)
  {
    if(!state.get_watchlist_handles().empty())
      system.watchlist_handle(state.get_watchlist_handles().front());
    if(!state.get_profile_handles().empty())
      system.profile_handle(state.get_profile_handles().front());
    if(!state.get_strategy_handles().empty()) {
      const auto handle = state.get_strategy_handles().front();
      backtest::assign_setup_strategy(
       system.main_setup(), handle, state.get_strategy(handle));
    }
  }

  void render_editor(this SystemsWindow& self, WindowContext& context)
  {
    auto& state = context.app_state();
    auto& system = *self.editing_;
    ImGui::TextUnformatted(self.editing_handle_ ? "Edit System"
                                                : "Add New System");
    ImGui::Separator();
    auto name = system.name();
    ImGui::InputTextWithHint("Name", "Unnamed", &name);
    system.name(std::move(name));
    self.render_watchlist(state, system);
    self.render_profile(state, system);
    self.render_strategy_performance(system);

    const auto* call = render_call_selector(state, system);
    self.render_setup(state, system.main_setup(), "Main Strategy", call);
    std::optional<std::size_t> remove_alternate;
    std::optional<std::pair<std::size_t, std::size_t>> reorder_alternate;
    for(auto index = std::size_t{}; index < system.alternate_strategies().size();
        ++index) {
      ImGui::PushID(static_cast<int>(index));
      auto& alternate = system.alternate_strategies()[index];
      auto activation = static_cast<int>(alternate.activation());
      constexpr const char* activation_modes[] = {"Always", "Failsafe"};
      ImGui::SeparatorText(
       std::format("Alternate Strategy {}", index + 1).c_str());
      ui::field_label(
       "Activation",
       "With Always, the alternate can act on its own fresh entry signal.\n"
       "With Failsafe, the previous Strategy's Entry Filter must have blocked "
       "the initial entry for a theoretical position that is still open. "
       "The alternate still needs its own fresh entry signal.");
      if(ImGui::Combo("##alternate_activation",
                      &activation,
                      activation_modes,
                      IM_ARRAYSIZE(activation_modes))) {
        alternate.activation(
         static_cast<backtest::AlternateStrategyActivation>(activation));
      }
      self.render_setup(state, alternate.setup(), "Strategy", call);
      if(index > 0 && ImGui::Button("Move up"))
        reorder_alternate = std::pair{index, index - 1};
      if(index > 0)
        ImGui::SameLine();
      if(index + 1 < system.alternate_strategies().size() &&
         ImGui::Button("Move down"))
        reorder_alternate = std::pair{index, index + 1};
      if(index + 1 < system.alternate_strategies().size())
        ImGui::SameLine();
      if(ImGui::Button("Remove alternate"))
        remove_alternate = index;
      ImGui::PopID();
    }
    if(reorder_alternate) {
      auto& alternates = system.alternate_strategies();
      std::swap(alternates[reorder_alternate->first],
                alternates[reorder_alternate->second]);
    } else if(remove_alternate) {
      auto& alternates = system.alternate_strategies();
      alternates.erase(alternates.begin() +
                       static_cast<std::ptrdiff_t>(*remove_alternate));
    }
    if(ImGui::Button("Add Alternate Strategy")) {
      const auto handle = state.get_strategy_handles().empty()
                           ? backtest::StrategyStoreHandle{}
                           : state.get_strategy_handles().front();
      auto setup = backtest::StrategySetup{};
      if(const auto* strategy = state.get_strategy_if_present(handle))
        backtest::assign_setup_strategy(setup, handle, *strategy);
      system.alternate_strategies().emplace_back(std::move(setup));
    }
    self.render_external_bindings(state, system);
    if(!self.configuration_error_.empty())
      ui::validation_message(self.configuration_error_.c_str());

    try {
      const auto calls = state.compiled_calls(system);
      if(calls && !calls->dangling_assets.empty())
        ImGui::TextDisabled(
         "Dangling Assets in Call (%zu records). Resolve in Calls.",
         calls->dangling_assets.size());
      if(calls && !calls->outside_watchlist.empty() &&
         ImGui::TreeNode("Outside Watchlist",
                         "Outside Watchlist (%zu)",
                         calls->outside_watchlist.size())) {
        ImGuiListClipper rows;
        rows.Begin(static_cast<int>(calls->outside_watchlist.size()));
        while(rows.Step()) {
          for(int i = rows.DisplayStart; i < rows.DisplayEnd; ++i)
            ImGui::Text("Record %zu", calls->outside_watchlist[i]);
        }
        ImGui::TreePop();
      }
    } catch(const std::invalid_argument& error) {
      ui::validation_message(error.what());
    }
    const auto external_error = state.external_configuration_error(system);
    if(!external_error.empty())
      ui::validation_message(external_error.c_str());
    const auto valid = state.is_system_ready(system);
    ImGui::BeginDisabled(!valid);
    if(ImGui::Button(self.editing_handle_ ? "OK" : "Create System"))
      self.submit(context, true);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(ImGui::Button("Cancel"))
      self.reset();
    if(self.editing_handle_) {
      const auto& original = state.get_system(*self.editing_handle_);
      ImGui::SameLine();
      const auto has_draft =
       system.name() != original.name() || !system.equivalent_rules(original);
      const auto draft_action = ui::apply_reset_button(has_draft, valid);
      if(draft_action == ui::DraftAction::Apply)
        self.submit(context, false);
      else if(draft_action == ui::DraftAction::Reset)
        self.editing_ = std::make_shared<backtest::System>(original);
    }
    if(!valid && external_error.empty())
      ui::validation_message("Select a non-empty Watchlist, a shared Profile, "
                             "and a Strategy for each setup.");
  }

  void render_external_bindings(this SystemsWindow&,
                                const ApplicationState& state,
                                backtest::System& system)
  {
    auto references = std::set<std::string>{};
    for(const auto& field : state.external_fields(system)) {
      if(!field.reference().empty())
        references.insert(field.reference());
    }
    auto& bindings = system.external_bindings();
    for(const auto& [reference, _] : bindings)
      references.insert(reference);
    if(references.empty())
      return;

    ImGui::SeparatorText("External Asset References");
    ImGui::PushID("external_bindings");
    auto index = 0;
    for(const auto& reference : references) {
      ImGui::PushID(index++);
      ImGui::TextUnformatted(reference.c_str());
      const auto binding = bindings.find(reference);
      const auto selected = binding == bindings.end()
                             ? backtest::AssetStoreHandle{}
                             : binding->second;
      const auto* asset = state.get_asset_if_present(selected);
      const auto* preview = asset              ? asset->name().c_str()
                            : selected.valid() ? "Missing Asset"
                                               : "Select an Asset";
      if(ImGui::BeginCombo("##asset", preview)) {
        if(ImGui::Selectable("Select an Asset", !selected.valid()))
          bindings.erase(reference);
        for(const auto handle : state.get_asset_handles()) {
          if(const auto* candidate = state.get_asset_if_present(handle)) {
            ImGui::PushID(static_cast<int>(handle.slot_index()));
            if(ImGui::Selectable(candidate->name().c_str(), selected == handle))
              bindings.insert_or_assign(reference, handle);
            ImGui::PopID();
          }
        }
        ImGui::EndCombo();
      }
      ImGui::PopID();
    }
    ImGui::PopID();
  }

  void render_watchlist(this SystemsWindow&,
                        const ApplicationState& state,
                        backtest::System& system)
  {
    ImGui::SeparatorText("Watchlist");
    const auto* selected =
     state.get_watchlist_if_present(system.watchlist_handle());
    if(ImGui::BeginCombo("##watchlist",
                         selected ? selected->name().c_str()
                                  : "Select a watchlist")) {
      for(const auto handle : state.get_watchlist_handles()) {
        const auto& watchlist = state.get_watchlist(handle);
        if(ImGui::Selectable(watchlist.name().c_str(),
                             handle == system.watchlist_handle()))
          system.watchlist_handle(handle);
      }
      ImGui::EndCombo();
    }
  }

  static auto render_call_selector(const ApplicationState& state,
                                   backtest::System& system)
   -> const backtest::Call*
  {
    const auto handle = system.call_handle();
    const auto* selected = state.get_call_if_present(handle);
    const auto* preview = selected         ? selected->name().c_str()
                          : handle.valid() ? "Unavailable"
                                           : "None";
    if(ImGui::BeginCombo("Call", preview)) {
      if(ImGui::Selectable("None", !handle.valid()))
        system.call_handle({});
      for(const auto option : state.get_call_handles()) {
        if(const auto* call = state.get_call_if_present(option)) {
          ImGui::PushID(static_cast<int>(option.slot_index()));
          if(ImGui::Selectable(call->name().c_str(), option == handle))
            system.call_handle(option);
          ImGui::PopID();
        }
      }
      ImGui::EndCombo();
    }
    return state.get_call_if_present(system.call_handle());
  }

  void render_setup(this SystemsWindow& self,
                    const ApplicationState& state,
                    backtest::StrategySetup& setup,
                    const char* title,
                    const backtest::Call* call)
  {
    ImGui::SeparatorText(title);
    const auto handle = setup.strategy_handle();
    const auto* strategy = state.get_strategy_if_present(handle);
    ui::field_label("Strategy");
    if(ImGui::BeginCombo("##strategy",
                         strategy ? strategy->name().c_str()
                                  : "Select a strategy")) {
      for(const auto candidate : state.get_strategy_handles()) {
        const auto& item = state.get_strategy(candidate);
        if(ImGui::Selectable(item.name().c_str(), candidate == handle) &&
           candidate != handle)
          backtest::assign_setup_strategy(setup, candidate, item);
      }
      ImGui::EndCombo();
    }
    if(call && state.get_strategy_if_present(setup.strategy_handle())) {
      const auto& fields = state.call_fields(setup.strategy_handle());
      if(!fields.empty())
        ImGui::SeparatorText("Call fields");
      for(const auto& [tag, field] : fields) {
        ImGui::PushID(tag.c_str());
        ImGui::PushID(field.c_str());
        const auto label =
         std::format("{} / {}", tag.empty() ? "Untagged" : tag, field);
        ui::field_label(label.c_str());
        auto group = setup.call_mappings().find(tag);
        auto selected = std::string{};
        if(group != setup.call_mappings().end()) {
          if(const auto it = group->second.find(field);
             it != group->second.end())
            selected = it->second;
        }
        if(ImGui::BeginCombo("##call_mapping",
                             selected.empty() ? "Select a field"
                                              : selected.c_str())) {
          if(ImGui::Selectable("Select a field", selected.empty()) &&
             group != setup.call_mappings().end()) {
            group->second.erase(field);
            if(group->second.empty())
              setup.call_mappings().erase(group);
          }
          for(const auto& name : call->fields_for(tag)) {
            if(ImGui::Selectable(name.c_str(), selected == name))
              setup.call_mappings()[tag][field] = name;
          }
          ImGui::EndCombo();
        }
        ImGui::PopID();
        ImGui::PopID();
      }
    }
    self.render_inputs(setup);
    self.render_entry_filter(setup);
  }

  void render_inputs(this SystemsWindow&, backtest::StrategySetup& setup)
  {
    ui::form_section(
     "Strategy Inputs",
     "These values override the Strategy defaults for this setup.");
    auto inputs = setup.inputs();
    if(inputs.empty()) {
      ImGui::TextDisabled("The selected Strategy has no inputs.");
      return;
    }
    for(auto index = std::size_t{}; index < inputs.size(); ++index) {
      auto& input = inputs[index];
      ImGui::PushID(static_cast<int>(index));
      ui::field_label(input.label().c_str());
      if(input.representation() ==
         pludux::NumericInputNode::ValueRepresentation::Decimal) {
        auto value = input.value();
        if(ImGui::InputDouble("##value", &value))
          input.value(value);
      } else if(input.representation() ==
                pludux::NumericInputNode::ValueRepresentation::SignedInteger) {
        auto value = static_cast<std::int64_t>(input.value());
        if(ImGui::InputScalar("##value", ImGuiDataType_S64, &value))
          input.value(static_cast<double>(value));
      } else {
        auto value = static_cast<std::uint64_t>(input.value());
        if(ImGui::InputScalar("##value", ImGuiDataType_U64, &value))
          input.value(static_cast<double>(value));
      }
      ImGui::PopID();
    }
    setup.inputs(std::move(inputs));
  }

  void render_profile(this SystemsWindow&,
                      const ApplicationState& state,
                      backtest::System& system)
  {
    ui::form_section(
     "Profile", "The Profile controls position sizing and capital protection.");
    const auto* selected =
     state.get_profile_if_present(system.profile_handle());
    ui::field_label("Profile");
    if(ImGui::BeginCombo("##system_profile",
                         selected ? selected->name().c_str()
                                  : "Select a profile")) {
      for(const auto handle : state.get_profile_handles()) {
        const auto& profile = state.get_profile(handle);
        if(ImGui::Selectable(profile.name().c_str(),
                             handle == system.profile_handle()))
          system.profile_handle(handle);
      }
      ImGui::EndCombo();
    }
  }

  void render_entry_filter(this SystemsWindow&, backtest::StrategySetup& setup)
  {
    ui::form_section("Entry Filter",
                     "Decide whether a fresh initial Requested Order may enter "
                     "Portfolio ranking.");
    auto entry_filter = setup.entry_filter();
    if(backtest::gui::entry_filter_node_editor(entry_filter))
      setup.entry_filter(std::move(entry_filter));
  }

  void render_strategy_performance(this SystemsWindow& self,
                                   backtest::System& system)
  {
    ui::form_section(
     "Strategy Performance Calculation",
     "Configure the shared Strategy Performance calculation for every "
     "Strategy in this System.");
    const auto& config = system.strategy_performance();
    const auto* win =
     bayesian_model_node_cast<backtest::BetaBernoulliModelNode>(
      config.bayesian().win_probability_model());
    const auto* winning =
     bayesian_model_node_cast<backtest::GammaPayoffModelNode>(
      config.bayesian().winning_payoff_model());
    const auto* losing =
     bayesian_model_node_cast<backtest::GammaPayoffModelNode>(
      config.bayesian().losing_payoff_model());
    if(!win || !winning || !losing) {
      ui::validation_message(
       "The selected Bayesian model is not supported by this editor.");
      return;
    }
    auto history_mode = static_cast<int>(config.history().mode());
    auto break_even = static_cast<int>(config.break_even_treatment());
    auto window = config.history().rolling_window();
    auto decay = config.history().exponential_decay();
    auto win_probability = win->prior_probability();
    auto win_strength = win->prior_strength();
    auto winning_mean = winning->prior_mean_magnitude();
    auto winning_strength = winning->prior_strength();
    auto winning_cv = winning->coefficient_of_variation();
    auto losing_mean = losing->prior_mean_magnitude();
    auto losing_strength = losing->prior_strength();
    auto losing_cv = losing->coefficient_of_variation();
    constexpr const char* history_modes[] = {
     "All history", "Rolling window", "Exponential decay"};
    constexpr const char* break_even_treatments[] = {
     "Skip", "Count as win", "Count as loss"};
    auto changed = false;
    ui::field_label("History mode");
    changed |= ImGui::Combo("##history_mode",
                            &history_mode,
                            history_modes,
                            IM_ARRAYSIZE(history_modes));
    if(history_mode ==
       static_cast<int>(
        backtest::StrategyPerformanceHistoryMode::RollingWindow)) {
      ui::field_label("Rolling window");
      changed |= ui::input_uint32("##history_window", window);
    } else if(history_mode ==
              static_cast<int>(
               backtest::StrategyPerformanceHistoryMode::ExponentialDecay)) {
      ui::field_label("Evidence decay");
      changed |=
       ImGui::InputDouble("##history_decay", &decay, 0.001, 0.01, "%.4f");
    }
    ui::field_label("Break-even treatment");
    changed |= ImGui::Combo("##break_even",
                            &break_even,
                            break_even_treatments,
                            IM_ARRAYSIZE(break_even_treatments));
    ui::field_label("Prior win probability");
    changed |= ImGui::InputDouble(
     "##win_probability", &win_probability, 0.01, 0.1, "%.4f");
    ui::field_label("Prior strength");
    changed |=
     ImGui::InputDouble("##win_strength", &win_strength, 0.1, 1.0, "%.4f");
    const auto edit_payoff = [&changed](const char* label,
                                        const char* id,
                                        double& mean,
                                        double& strength,
                                        double& cv) {
      ImGui::SeparatorText(label);
      ui::field_label("Prior mean magnitude");
      changed |= ImGui::InputDouble(
       std::format("##{}_mean", id).c_str(), &mean, 0.001, 0.01, "%.4f");
      ui::field_label("Prior strength");
      changed |= ImGui::InputDouble(std::format("##{}_strength", id).c_str(),
                                    &strength,
                                    0.001,
                                    0.01,
                                    "%.4f");
      ui::field_label("Coefficient of variation");
      changed |= ImGui::InputDouble(
       std::format("##{}_cv", id).c_str(), &cv, 0.01, 0.1, "%.4f");
    };
    edit_payoff("Bayesian winning payoff",
                "winning",
                winning_mean,
                winning_strength,
                winning_cv);
    edit_payoff("Bayesian losing payoff",
                "losing",
                losing_mean,
                losing_strength,
                losing_cv);
    if(changed) {
      try {
        system.strategy_performance(backtest::StrategyPerformanceConfig{
         backtest::StrategyPerformanceHistoryPolicy{
          static_cast<backtest::StrategyPerformanceHistoryMode>(history_mode),
          window,
          decay},
         backtest::StrategyPerformanceBayesianConfig{
          backtest::BayesianWinModelNode{
           backtest::BetaBernoulliModelNode{win_probability, win_strength}},
          backtest::BayesianPayoffModelNode{backtest::GammaPayoffModelNode{
           winning_mean, winning_strength, winning_cv}},
          backtest::BayesianPayoffModelNode{backtest::GammaPayoffModelNode{
           losing_mean, losing_strength, losing_cv}}},
         static_cast<backtest::StrategyPerformanceBreakEvenTreatment>(
          break_even)});
        self.configuration_error_.clear();
      } catch(const std::exception& error) {
        self.configuration_error_ = error.what();
      }
    }
  }

  void submit(this SystemsWindow& self,
              WindowContext& context,
              bool reset_on_success)
  {
    auto value = *self.editing_;
    if(!context.app_state().is_system_ready(value))
      return;
    if(!context.prepare_resource_name<backtest::SystemStoreHandle>(
        value, self.editing_handle_)) {
      return;
    }
    self.editing_->name(value.name());
    context.push_edit(
     self.editing_handle_ ? "Edit System" : "Add System",
     [handle = self.editing_handle_,
      value = std::move(value)](ApplicationState& candidate) mutable {
       if(handle)
         candidate.update_system(*handle, std::move(value));
       else if(const auto added = candidate.add_system(std::move(value)))
         candidate.select_system(*added);
     });
    if(reset_on_success)
      self.reset();
  }

  void reset(this SystemsWindow& self) noexcept
  {
    self.editing_handle_.reset();
    self.editing_.reset();
    self.configuration_error_.clear();
  }
};

} // namespace pludux::apps
