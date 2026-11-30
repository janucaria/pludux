module;

#include <algorithm>
#include <cstddef>
#include <functional>
#include <list>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

export module pludux.apps.backtest.command_executor;

import pludux.backtest;
import pludux.apps.backtest.application_state;
import pludux.apps.backtest.state_diff;

export namespace pludux::apps {

using ApplicationAction = std::function<void(ApplicationState&)>;
using ApplicationStateLoader = std::function<ApplicationState()>;

struct EditCommand {
  std::string label;
  ApplicationAction action;
  std::optional<std::string> merge_key;
};

struct ViewCommand {
  ApplicationAction action;
};

struct ReplaceApplicationCommand {
  ApplicationStateLoader loader;
};

struct UndoCommand {};
struct RedoCommand {};

using CommandVariant = std::variant<EditCommand,
                                    ViewCommand,
                                    ReplaceApplicationCommand,
                                    UndoCommand,
                                    RedoCommand>;

enum class ExecutionEffect {
  None,
  ViewChanged,
  CallsChanged,
  DocumentChanged,
  ApplicationReplaced
};

class CommandExecutor {
public:
  static constexpr auto history_limit = std::size_t{100};

  auto execute(this CommandExecutor& self, ApplicationState& app_state)
   -> ExecutionEffect
  {
    self.affected_call_portfolios_.clear();
    self.last_effect_ = ExecutionEffect::None;
    while(!self.pending_commands_.empty()) {
      auto command = std::move(self.pending_commands_.front());
      self.pending_commands_.pop_front();
      const auto command_effect = std::visit(
       [&]<typename TCommand>(TCommand&& value) {
         return self.visit_command(std::forward<TCommand>(value), app_state);
       },
       std::move(command));
      self.last_effect_ = std::max(self.last_effect_, command_effect);
    }
    return self.last_effect_;
  }

  ExecutionEffect last_effect() const noexcept
  {
    return last_effect_;
  }

  void push(this CommandExecutor& self, CommandVariant command)
  {
    self.pending_commands_.push_back(std::move(command));
  }

  auto affected_call_portfolios() const noexcept
   -> const std::vector<backtest::PortfolioStoreHandle>&
  {
    return affected_call_portfolios_;
  }

  auto can_undo(this const CommandExecutor& self) noexcept -> bool
  {
    return !self.undo_stack_.empty();
  }

  auto can_redo(this const CommandExecutor& self) noexcept -> bool
  {
    return !self.redo_stack_.empty();
  }

  auto undo_label(this const CommandExecutor& self) noexcept
   -> const std::string*
  {
    return self.undo_stack_.empty() ? nullptr : &self.undo_stack_.back().label;
  }

  auto redo_label(this const CommandExecutor& self) noexcept
   -> const std::string*
  {
    return self.redo_stack_.empty() ? nullptr : &self.redo_stack_.back().label;
  }

  auto undo_size(this const CommandExecutor& self) noexcept -> std::size_t
  {
    return self.undo_stack_.size();
  }

  auto redo_size(this const CommandExecutor& self) noexcept -> std::size_t
  {
    return self.redo_stack_.size();
  }

private:
  using HistoryState = std::variant<StateDiff, ApplicationState>;

  struct HistoryEntry {
    std::string label;
    HistoryState state;
    std::optional<std::string> merge_key;
  };

  std::list<CommandVariant> pending_commands_;
  std::vector<HistoryEntry> undo_stack_;
  std::vector<HistoryEntry> redo_stack_;
  bool can_coalesce_{};
  ExecutionEffect last_effect_{ExecutionEffect::None};
  std::vector<backtest::PortfolioStoreHandle> affected_call_portfolios_;

  void record_affected_call_portfolios(
   const std::vector<backtest::PortfolioStoreHandle>& affected)
  {
    for(const auto portfolio : affected) {
      if(std::ranges::find(affected_call_portfolios_, portfolio) ==
         affected_call_portfolios_.end())
        affected_call_portfolios_.push_back(portfolio);
    }
  }

  static void push_bounded(std::vector<HistoryEntry>& stack, HistoryEntry entry)
  {
    if(stack.size() == history_limit) {
      stack.erase(stack.begin());
    }
    stack.push_back(std::move(entry));
  }

  void end_coalescing(this CommandExecutor& self) noexcept
  {
    self.can_coalesce_ = false;
  }

  auto visit_command(this CommandExecutor& self,
                     EditCommand command,
                     ApplicationState& app_state) -> ExecutionEffect
  {
    auto candidate = app_state;
    command.action(candidate);
    auto inverse =
     create_state_diff(candidate.workspace(), app_state.workspace());
    const auto document_changed = !inverse.empty(candidate.workspace());
    const auto view_changed = candidate.view_state() != app_state.view_state();

    const auto calls_changed =
     inverse.only_calls_changed(candidate.workspace());
    if(document_changed && !calls_changed) {
      // Application replaces its runners for every document edit.  Include
      // result invalidation in this same candidate transaction so a fresh
      // runner can never resume a partial result from the previous snapshot.
      candidate.reset_all_portfolios();
      inverse = create_state_diff(candidate.workspace(), app_state.workspace());
    }
    // Existing runners hold references to Asset, Market, and Broker objects.
    // A Calls-only or view-only edit keeps those objects in place.
    if(calls_changed)
      self.record_affected_call_portfolios(app_state.apply_call_resources(
       candidate.document_state().call_handles(),
       candidate.store().descriptor().call_resolver(),
       candidate.store().arena().calls()));
    else if(document_changed)
      app_state = std::move(candidate);
    if(view_changed && (!document_changed || calls_changed))
      app_state.view_state(candidate.view_state());

    if(!document_changed) {
      self.end_coalescing();
      return view_changed ? ExecutionEffect::ViewChanged
                          : ExecutionEffect::None;
    }

    const auto coalesce =
     self.can_coalesce_ && command.merge_key && !self.undo_stack_.empty() &&
     self.undo_stack_.back().merge_key == command.merge_key;
    if(!coalesce) {
      push_bounded(self.undo_stack_,
                   HistoryEntry{std::move(command.label),
                                std::move(inverse),
                                std::move(command.merge_key)});
    }
    self.redo_stack_.clear();
    self.can_coalesce_ = self.undo_stack_.back().merge_key.has_value();
    return calls_changed ? ExecutionEffect::CallsChanged
                         : ExecutionEffect::DocumentChanged;
  }

  auto visit_command(this CommandExecutor& self,
                     ViewCommand command,
                     ApplicationState& app_state) -> ExecutionEffect
  {
    const auto previous_view = app_state.view_state();
    command.action(app_state);
    self.end_coalescing();
    return previous_view == app_state.view_state()
            ? ExecutionEffect::None
            : ExecutionEffect::ViewChanged;
  }

  auto visit_command(this CommandExecutor& self,
                     ReplaceApplicationCommand command,
                     ApplicationState& app_state) -> ExecutionEffect
  {
    auto replacement = command.loader();
    push_bounded(self.undo_stack_,
                 HistoryEntry{"Open Application",
                              std::move(app_state),
                              std::nullopt});
    app_state = std::move(replacement);
    self.redo_stack_.clear();
    self.end_coalescing();
    return ExecutionEffect::ApplicationReplaced;
  }

  auto visit_command(this CommandExecutor& self,
                     UndoCommand,
                     ApplicationState& app_state) -> ExecutionEffect
  {
    self.end_coalescing();
    if(self.undo_stack_.empty()) {
      return ExecutionEffect::None;
    }

    auto entry = std::move(self.undo_stack_.back());
    self.undo_stack_.pop_back();
    if(auto* replacement = std::get_if<ApplicationState>(&entry.state)) {
      auto inverse = std::move(app_state);
      app_state = std::move(*replacement);
      push_bounded(self.redo_stack_,
                   HistoryEntry{std::move(entry.label),
                                std::move(inverse),
                                std::nullopt});
      return ExecutionEffect::ApplicationReplaced;
    }

    const auto previous = app_state;
    const auto& patch = std::get<StateDiff>(entry.state);
    const auto calls_changed = patch.only_calls_changed(previous.workspace());
    if(calls_changed)
      self.record_affected_call_portfolios(
       patch.apply_calls(app_state.workspace()));
    else
      app_state = ApplicationState{patch.apply(previous.workspace()),
                                   previous.view_state()};
    auto inverse =
     create_state_diff(app_state.workspace(), previous.workspace());
    push_bounded(
     self.redo_stack_,
     HistoryEntry{std::move(entry.label), std::move(inverse), std::nullopt});
    return calls_changed ? ExecutionEffect::CallsChanged
                         : ExecutionEffect::DocumentChanged;
  }

  auto visit_command(this CommandExecutor& self,
                     RedoCommand,
                     ApplicationState& app_state) -> ExecutionEffect
  {
    self.end_coalescing();
    if(self.redo_stack_.empty()) {
      return ExecutionEffect::None;
    }

    auto entry = std::move(self.redo_stack_.back());
    self.redo_stack_.pop_back();
    if(auto* replacement = std::get_if<ApplicationState>(&entry.state)) {
      auto inverse = std::move(app_state);
      app_state = std::move(*replacement);
      push_bounded(self.undo_stack_,
                   HistoryEntry{std::move(entry.label),
                                std::move(inverse),
                                std::nullopt});
      return ExecutionEffect::ApplicationReplaced;
    }

    const auto previous = app_state;
    const auto& patch = std::get<StateDiff>(entry.state);
    const auto calls_changed = patch.only_calls_changed(previous.workspace());
    if(calls_changed)
      self.record_affected_call_portfolios(
       patch.apply_calls(app_state.workspace()));
    else
      app_state = ApplicationState{patch.apply(previous.workspace()),
                                   previous.view_state()};
    auto inverse =
     create_state_diff(app_state.workspace(), previous.workspace());
    push_bounded(
     self.undo_stack_,
     HistoryEntry{std::move(entry.label), std::move(inverse), std::nullopt});
    return calls_changed ? ExecutionEffect::CallsChanged
                         : ExecutionEffect::DocumentChanged;
  }
};

} // namespace pludux::apps
