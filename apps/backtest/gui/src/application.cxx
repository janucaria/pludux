module;

#include <algorithm>
#include <chrono>
#include <format>
#include <fstream>
#include <functional>
#include <list>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <implot.h>
#include <jsoncons/json.hpp>

export module pludux.apps.backtest;

export import pludux.apps.backtest.application_state;
export import pludux.apps.backtest.state_diff;
export import :window_context;
export import pludux.apps.backtest.serialization;
export import :actions;
export import :backtest_execution_status;
export import pludux.apps.backtest.command_executor;
import :ui.theme;
import :ui.widgets;
import :windows;

export namespace std {

template<>
struct hash<pludux::backtest::PortfolioStoreHandle> {
  auto operator()(const pludux::backtest::PortfolioStoreHandle& handle)
   const noexcept -> size_t
  {
    const auto slot_hash =
     std::hash<pludux::backtest::StoreIndex>{}(handle.slot_index());
    const auto generation_hash =
     std::hash<pludux::backtest::StoreGeneration>{}(handle.generation());

    return slot_hash ^ (generation_hash << 1);
  }
};

} // namespace std

export namespace pludux::apps {

class Application {
public:
  Application()
  : window_size_{0, 0}
  {
  }

  void on_before_main_loop(this Application& self)
  {
    auto& app_state = self.app_state_;

    ImPlot::GetStyle().UseISO8601 = true;
    ImPlot::GetStyle().UseLocalTime = true;
    ImPlot::GetStyle().Use24HourClock = true;

    if(app_state.get_market_handles().empty()) {
      auto default_market = backtest::Market{"Default"};
      app_state.add_market(std::move(default_market));
    }

    if(app_state.get_broker_handles().empty()) {
      auto default_broker = backtest::Broker{"Default"};
      app_state.add_broker(std::move(default_broker));
    }

    if(app_state.get_profile_handles().empty()) {
      auto default_profile =
       backtest::Profile{"Default",
                         backtest::PositionSizingNode{
                          backtest::RiskDistancePositionSizing{0.01}}};
      app_state.add_profile(std::move(default_profile));
    }

// run in debug mode and not in emscripten
#if !defined(__EMSCRIPTEN__) && !defined(NDEBUG) && 1

    {
      const auto csv_path =
       get_env_var("PLUDUX_BACKTEST_CSV_DATA_PATH_1").value_or("");

      if(!csv_path.empty()) {
        LoadAssetCsvAction{csv_path}(app_state);
      }
    }

    {
      const auto csv_path =
       get_env_var("PLUDUX_BACKTEST_CSV_DATA_PATH_2").value_or("");

      if(!csv_path.empty()) {
        LoadAssetCsvAction{csv_path}(app_state);
      }
    }

#endif

    app_state.sync_setup_inputs();
    for(const auto portfolio_handle : app_state.get_portfolio_handles()) {
      self.recreate_portfolio_runner(app_state, portfolio_handle);
    }
  }

  void on_after_main_loop(this Application& self)
  {
  }

  void set_window_size(this Application& self, int width, int height)
  {
    self.window_size_ =
     ImVec2{static_cast<float>(width), static_cast<float>(height)};
  }

  void on_update(this Application& self, bool touch_input_enabled)
  {
    auto& app_state = self.app_state_;
    auto& store = app_state.store();
    auto& alert_messages = self.alert_messages_;

    auto& portfolio_handles = app_state.get_portfolio_handles();

    // sync backtest runners with backtest handles in the app state, and run the
    // backtests
    for(auto it = self.running_portfolios_.begin();
        it != self.running_portfolios_.end();) {
      const auto& portfolio_handle = it->first;

      if(std::ranges::find(portfolio_handles, portfolio_handle) ==
         portfolio_handles.end()) {
        self.portfolio_execution_statuses_.erase(portfolio_handle);
        it = self.running_portfolios_.erase(it);
      } else {
        ++it;
      }
    }

    if(!portfolio_handles.empty()) {
      // Advance as many union timestamps as the frame budget permits.
      // A PortfolioRunner timestamp is atomic, so check the deadline before
      // every one-timestamp batch rather than after a larger batch.
      const auto update_deadline =
       std::chrono::steady_clock::now() + std::chrono::milliseconds{1000 / 60};

      auto made_progress = true;
      while(made_progress && std::chrono::steady_clock::now() < update_deadline) {
        made_progress = false;
        for(const auto portfolio_handle : portfolio_handles) {
          if(std::chrono::steady_clock::now() >= update_deadline) {
            break;
          }

          auto& portfolio = app_state.get_portfolio(portfolio_handle);

          const auto runner_it = self.running_portfolios_.find(portfolio_handle);
          if(runner_it == self.running_portfolios_.end()) {
            continue;
          }

          auto& results =
            store.get_or_create_portfolio_results(portfolio_handle);
          auto& portfolio_runner = runner_it->second;
          if(portfolio_runner.is_failed()) {
            continue;
          }
          const auto total = portfolio_runner.total_timestamps();
          if(results.timeline().size() >= total) {
            continue;
          }

          try {
            made_progress |= portfolio_runner.run_batch(results, 1) != 0;
          } catch(const std::exception& e) {
            portfolio_runner.is_failed(true);
            self.portfolio_execution_statuses_[portfolio_handle] =
             BacktestExecutionStatus{BacktestExecutionPhase::Failed,
                                      results.timeline().size(),
                                      total,
                                     e.what()};

            const auto error_message = std::format(
             "Portfolio '{}' failed: {}", portfolio.name(), e.what());
            alert_messages.push_back(error_message);
          }
        }

      }

      // Publish progress once per portfolio after scheduling. This keeps the
      // hot loop focused on executing individual timestamps.
      for(const auto portfolio_handle : portfolio_handles) {
        const auto runner_it = self.running_portfolios_.find(portfolio_handle);
        if(runner_it == self.running_portfolios_.end() ||
           runner_it->second.is_failed()) {
          continue;
        }

        const auto& results = store.get_or_create_portfolio_results(portfolio_handle);
        const auto total = runner_it->second.total_timestamps();
        self.portfolio_execution_statuses_[portfolio_handle] =
         BacktestExecutionStatus{results.timeline().size() >= total
                                  ? BacktestExecutionPhase::Completed
                                  : BacktestExecutionPhase::Running,
                                 results.timeline().size(),
                                 total};
      }
    }

    ui::apply_dark_theme(touch_input_enabled);
    ui::set_touch_input_enabled(touch_input_enabled);

    auto window_context = WindowContext{
     app_state,
     alert_messages,
     self.command_executor_,
     self.discard_all_drafts_requested_,
     [&self](const auto& handle) {
       const auto it = self.portfolio_execution_statuses_.find(handle);
       return it == self.portfolio_execution_statuses_.end() ? nullptr
                                                             : &it->second;
     }};

    try {
      self.dockspace_window_.render(window_context);
      if(self.discard_all_drafts_requested_) {
         self.assets_window_.discard_draft();
         self.calls_window_.discard_draft();
         self.watchlists_window_.discard_draft();
          self.strategies_window_.discard_draft();
          self.profiles_window_.discard_draft();
          self.systems_window_.discard_draft();
         self.markets_window_.discard_draft();
         self.brokers_window_.discard_draft();
         self.portfolios_window_.discard_draft();
         self.discard_all_drafts_requested_ = false;
      }
      self.backtest_chart_window_.render(window_context);
      auto backtest_overview = BacktestOverviewWindow{};
      backtest_overview.render(window_context);
      self.trade_list_window_.render(window_context);
      self.events_window_.render(window_context);
      self.assets_window_.render(window_context);
      self.calls_window_.render(window_context);
      self.watchlists_window_.render(window_context);
       self.strategies_window_.render(window_context);
       self.profiles_window_.render(window_context);
       self.systems_window_.render(window_context);
      self.markets_window_.render(window_context);
      self.brokers_window_.render(window_context);
      self.portfolios_window_.render(window_context);
    } catch(const std::exception& e) {
      const auto error_message = std::format("Error: {}", e.what());
      alert_messages.push_back(error_message);
    }

    try {
      self.command_executor_.execute(app_state);
    } catch(const std::exception& e) {
      alert_messages.push_back(std::format("Error: {}", e.what()));
    }

    try {
      const auto effect = self.command_executor_.last_effect();
      if(effect == ExecutionEffect::ApplicationReplaced) {
        if(!self.dockspace_window_.uses_single_pane()) {
          const auto& settings = app_state.imgui_ini_settings();
          ImGui::LoadIniSettingsFromMemory(settings.c_str(), settings.size());
        }
        if(app_state.has_duplicate_resource_names()) {
          alert_messages.push_back(
           "This workspace contains duplicate resource names. Look for "
           "rows marked Duplicate name and rename them to resolve conflicts.");
        }
      }
      if(effect == ExecutionEffect::CallsChanged) {
        const auto& affected =
         self.command_executor_.affected_call_portfolios();
        for(const auto handle : affected) {
          self.running_portfolios_.erase(handle);
          self.portfolio_execution_statuses_.erase(handle);
        }
        if(std::ranges::find(affected, app_state.selected_portfolio_handle()) !=
           affected.end())
          self.backtest_chart_window_.invalidate_results();
        for(const auto handle : affected)
          self.recreate_portfolio_runner(app_state, handle);
      }
      if(effect == ExecutionEffect::DocumentChanged ||
          effect == ExecutionEffect::ApplicationReplaced) {
        // Every runner is replaced below.  Its result must be discarded before
        // the replacement can consume it, otherwise a new runner resumes an
        // old, partial timeline.
        app_state.reset_all_portfolios();
        self.backtest_chart_window_.invalidate_results();
        self.running_portfolios_.clear();
        self.portfolio_execution_statuses_.clear();
        for(const auto portfolio_handle : app_state.get_portfolio_handles()) {
          self.recreate_portfolio_runner(app_state, portfolio_handle);
        }
      }
    } catch(const std::exception& e) {
      const auto error_message = std::format("Error: {}", e.what());
      alert_messages.push_back(error_message);
    }

    if(!alert_messages.empty()) {
      const auto& alert_message = alert_messages.front();

      ImGui::OpenPopup("Alerts");

      if(ImGui::BeginPopupModal(
          "Alerts", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("%s", alert_message.c_str());

        if(ImGui::Button("OK")) {
          alert_messages.pop_front();
          ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
      }
    }
  }

private:
  void
  recreate_portfolio_runner(this Application& self,
                            ApplicationState& app_state,
                            backtest::PortfolioStoreHandle portfolio_handle)
  {
    auto runner = app_state.workspace().make_portfolio_runner(portfolio_handle);
    if(!runner) {
      self.portfolio_execution_statuses_.erase(portfolio_handle);
      return;
    }
    const auto total = runner->total_timestamps();
    self.running_portfolios_.insert_or_assign(portfolio_handle,
                                              std::move(*runner));
    self.portfolio_execution_statuses_.insert_or_assign(
     portfolio_handle,
     BacktestExecutionStatus{total == 0 ? BacktestExecutionPhase::Completed
                                        : BacktestExecutionPhase::Waiting,
                             0,
                             total});
  }

  ImVec2 window_size_;

  DockspaceWindow dockspace_window_;
  BacktestChartWindow backtest_chart_window_;
  AssetsWindow assets_window_;
  CallsWindow calls_window_;
  WatchlistsWindow watchlists_window_;
   StrategiesWindow strategies_window_;
   ProfilesWindow profiles_window_;
  SystemsWindow systems_window_;
  MarketsWindow markets_window_;
  BrokersWindow brokers_window_;
  PortfoliosWindow portfolios_window_;
  TradeListWindow trade_list_window_;
  EventsWindow events_window_;

  ApplicationState app_state_;
  std::unordered_map<backtest::PortfolioStoreHandle, backtest::PortfolioRunner>
   running_portfolios_;
  std::unordered_map<backtest::PortfolioStoreHandle, BacktestExecutionStatus>
   portfolio_execution_statuses_;
  std::list<std::string> alert_messages_;
  CommandExecutor command_executor_{};
  bool discard_all_drafts_requested_{false};
};

} // namespace pludux::apps
