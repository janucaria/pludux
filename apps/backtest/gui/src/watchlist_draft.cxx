module;

#include <algorithm>
#include <cstddef>
#include <ctime>
#include <format>
#include <initializer_list>
#include <istream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <jsoncons/json.hpp>

export module pludux.apps.backtest.watchlist_draft;

import pludux.backtest;

export namespace pludux::apps {

using WatchlistAssetReference =
 std::variant<backtest::AssetStoreHandle, std::string>;

struct WatchlistChangeDraft {
  WatchlistAssetReference asset;
  backtest::WatchlistEventAction action;
};

struct WatchlistDateDraft {
  std::string date;
  // The editor displays each action separately while retaining saved event
  // order.
  std::vector<WatchlistChangeDraft> changes;
};

struct ImportedAssetMatch {
  std::vector<backtest::AssetStoreHandle> candidates;
  backtest::AssetStoreHandle selected;
};

auto match_imported_asset(std::string_view name,
                          const backtest::Workspace& workspace)
 -> ImportedAssetMatch;

struct WatchlistDraft {
  std::string name;
  std::vector<WatchlistAssetReference> initial_assets;
  std::vector<WatchlistDateDraft> dates;
  std::map<std::string, ImportedAssetMatch> matches;
  bool imported{};

  auto asset_handle(this const WatchlistDraft& self,
                    const WatchlistAssetReference& reference)
   -> backtest::AssetStoreHandle
  {
    if(const auto* handle = std::get_if<backtest::AssetStoreHandle>(&reference))
      return *handle;
    return self.matches.at(std::get<std::string>(reference)).selected;
  }

  void discard_asset_name(this WatchlistDraft& self, std::string_view name);
};

struct WatchlistAssetListEdit {
  std::set<std::size_t> removed_rows;
  std::vector<backtest::AssetStoreHandle> added_assets;

  void apply_to(this const WatchlistAssetListEdit& self, WatchlistDraft& draft);
  void apply_to(this const WatchlistAssetListEdit& self,
                WatchlistDateDraft& date,
                backtest::WatchlistEventAction action);
};

auto edit_watchlist_draft(const backtest::Watchlist& watchlist)
 -> WatchlistDraft;

auto import_watchlist_draft(std::istream& input,
                            const backtest::Workspace& workspace)
 -> WatchlistDraft;

auto make_watchlist(const WatchlistDraft& draft,
                    const backtest::Workspace& workspace)
 -> backtest::Watchlist;

inline auto watchlist_event_date_text(double datetime) -> std::string
{
  if(datetime >= static_cast<double>(std::numeric_limits<std::time_t>::min()) &&
     datetime < static_cast<double>(std::numeric_limits<std::time_t>::max())) {
    const auto timestamp = static_cast<std::time_t>(datetime);
    if(const auto* calendar = std::localtime(&timestamp)) {
      const auto date = std::format("{:04}-{:02}-{:02}",
                                    calendar->tm_year + 1900,
                                    calendar->tm_mon + 1,
                                    calendar->tm_mday);
      try {
        if(backtest::parse_candle_datetime(date) == datetime)
          return date;
      } catch(const std::invalid_argument&) {
        // The numeric representation still preserves stored timestamps.
      }
    }
  }
  return std::format("{:.17g}", datetime);
}

} // namespace pludux::apps

namespace pludux::apps {
namespace {

using backtest::WatchlistEventAction;
using jsoncons::ojson;

void remove_asset_rows(auto& rows, const std::set<std::size_t>& removed)
{
  auto retained = rows.begin();
  for(auto row = rows.begin(); row != rows.end(); ++row) {
    if(removed.contains(static_cast<std::size_t>(row - rows.begin())))
      continue;
    if(retained != row)
      *retained = std::move(*row);
    ++retained;
  }
  rows.erase(retained, rows.end());
}

void check_fields(const ojson& value,
                  std::string_view path,
                  std::initializer_list<std::string_view> keys)
{
  if(!value.is_object())
    throw std::invalid_argument{std::format("{} must be an object", path)};
  for(const auto& field : value.object_range()) {
    if(std::ranges::find(keys, field.key()) == keys.end())
      throw std::invalid_argument{
       std::format("{} has an unknown field '{}'", path, field.key())};
  }
}

auto read_name(const ojson& value, std::string_view path) -> std::string
{
  if(value.is_string()) {
    auto name = value.as<std::string>();
    if(name.find_first_not_of(" \t\r\n\f\v") != std::string::npos)
      return name;
  }
  throw std::invalid_argument{
   std::format("{} must be a nonblank string", path)};
}

auto read_asset_names(const ojson& value, std::string_view path)
 -> std::vector<WatchlistAssetReference>
{
  if(!value.is_array())
    throw std::invalid_argument{std::format("{} must be an array", path)};
  auto names = std::vector<WatchlistAssetReference>{};
  for(const auto& item : value.array_range())
    names.emplace_back(
     read_name(item, std::format("{}[{}]", path, names.size())));
  return names;
}

auto parse_import_date(std::string_view date) -> double
{
  if(date.size() == 10 && date[4] == '-' && date[7] == '-' &&
     date.find_first_not_of("0123456789-") == std::string::npos)
    return backtest::parse_candle_datetime(date);
  throw std::invalid_argument{"Expected a YYYY-MM-DD date"};
}

auto import_date(const ojson& event, std::string_view path) -> std::string
{
  const auto field = std::format("{}.date", path);
  if(!event.contains("date"))
    throw std::invalid_argument{std::format("{} is required", field)};
  auto date = read_name(event.at("date"), field);
  try {
    parse_import_date(date);
  } catch(const std::invalid_argument&) {
    throw std::invalid_argument{
     std::format("{} must be a valid YYYY-MM-DD date", field)};
  }
  return date;
}

} // namespace

auto match_imported_asset(std::string_view name,
                          const backtest::Workspace& workspace)
 -> ImportedAssetMatch
{
  auto exact = std::vector<backtest::AssetStoreHandle>{};
  auto partial = std::vector<backtest::AssetStoreHandle>{};
  for(const auto handle : workspace.get_asset_handles()) {
    const auto* asset = workspace.get_asset_if_present(handle);
    if(!asset)
      continue;
    if(asset->name() == name)
      exact.push_back(handle);
    else if(asset->name().find(name) != std::string::npos)
      partial.push_back(handle);
  }
  auto candidates = exact.empty() ? std::move(partial) : std::move(exact);
  const auto selected =
   candidates.size() == 1 ? candidates.front() : backtest::AssetStoreHandle{};
  return {std::move(candidates), selected};
}

void WatchlistAssetListEdit::apply_to(this const WatchlistAssetListEdit& self,
                                      WatchlistDraft& draft)
{
  remove_asset_rows(draft.initial_assets, self.removed_rows);
  draft.initial_assets.insert(draft.initial_assets.end(),
                              self.added_assets.begin(),
                              self.added_assets.end());
}

void WatchlistAssetListEdit::apply_to(this const WatchlistAssetListEdit& self,
                                      WatchlistDateDraft& date,
                                      WatchlistEventAction action)
{
  remove_asset_rows(date.changes, self.removed_rows);
  for(const auto handle : self.added_assets)
    date.changes.push_back({handle, action});
}

void WatchlistDraft::discard_asset_name(this WatchlistDraft& self,
                                        std::string_view name)
{
  const auto source_name = std::string{name};
  const auto matches_name = [&](const WatchlistAssetReference& reference) {
    const auto* source = std::get_if<std::string>(&reference);
    return source && *source == source_name;
  };
  std::erase_if(self.initial_assets, matches_name);
  for(auto date = self.dates.begin(); date != self.dates.end();) {
    const auto removed = std::erase_if(date->changes, [&](const auto& change) {
      return matches_name(change.asset);
    });
    if(removed > 0 && date->changes.empty())
      date = self.dates.erase(date);
    else
      ++date;
  }
  self.matches.erase(source_name);
}

auto edit_watchlist_draft(const backtest::Watchlist& watchlist)
 -> WatchlistDraft
{
  auto draft = WatchlistDraft{};
  draft.name = watchlist.name();
  draft.initial_assets.assign(watchlist.asset_handles().begin(),
                              watchlist.asset_handles().end());
  for(const auto& event : watchlist.events()) {
    auto date = watchlist_event_date_text(event.datetime);
    if(draft.dates.empty() || draft.dates.back().date != date)
      draft.dates.push_back({std::move(date), {}});
    draft.dates.back().changes.push_back({event.asset_handle, event.action});
  }
  return draft;
}

auto import_watchlist_draft(std::istream& input,
                            const backtest::Workspace& workspace)
 -> WatchlistDraft
{
  const auto json =
   ojson::parse(input, jsoncons::json_options{}.allow_comments(false));
  check_fields(json, "Watchlist", {"name", "initialAssets", "events"});
  if(!json.contains("name") || !json.contains("initialAssets"))
    throw std::invalid_argument{"Watchlist requires name and initialAssets"};

  auto draft = WatchlistDraft{};
  draft.imported = true;
  draft.name = read_name(json.at("name"), "name");
  draft.initial_assets =
   read_asset_names(json.at("initialAssets"), "initialAssets");
  auto dates = std::map<std::string, WatchlistDateDraft>{};
  if(json.contains("events")) {
    const auto& events = json.at("events");
    if(!events.is_array())
      throw std::invalid_argument{"events must be an array"};
    auto index = 0u;
    for(const auto& event : events.array_range()) {
      const auto path = std::format("events[{}]", index++);
      check_fields(event, path, {"date", "add", "remove"});
      auto date = import_date(event, path);
      auto& group =
       dates.try_emplace(date, WatchlistDateDraft{date}).first->second;
      const auto before = group.changes.size();
      for(const auto action :
          {WatchlistEventAction::Add, WatchlistEventAction::Remove}) {
        const auto key = action == WatchlistEventAction::Add ? "add" : "remove";
        if(event.contains(key)) {
          for(auto& name :
              read_asset_names(event.at(key), std::format("{}.{}", path, key)))
            group.changes.push_back({std::move(name), action});
        }
      }
      if(group.changes.size() == before)
        throw std::invalid_argument{
         std::format("{} must add or remove an Asset", path)};
    }
  }

  const auto resolve = [&](const WatchlistAssetReference& reference) {
    const auto& name = std::get<std::string>(reference);
    if(!draft.matches.contains(name))
      draft.matches.emplace(name, match_imported_asset(name, workspace));
  };
  for(const auto& name : draft.initial_assets)
    resolve(name);
  for(auto& [date, group] : dates) {
    for(const auto& change : group.changes)
      resolve(change.asset);
    draft.dates.push_back(std::move(group));
  }
  return draft;
}

auto make_watchlist(const WatchlistDraft& draft,
                    const backtest::Workspace& workspace) -> backtest::Watchlist
{
  const auto resolve = [&](const WatchlistAssetReference& reference) {
    const auto handle = draft.asset_handle(reference);
    if(draft.imported && !workspace.get_asset_if_present(handle))
      throw std::invalid_argument{
       "Resolve all Asset names before creating the Watchlist"};
    return handle;
  };
  auto initial = std::vector<backtest::AssetStoreHandle>{};
  for(const auto& reference : draft.initial_assets)
    initial.push_back(resolve(reference));

  auto events = std::vector<backtest::WatchlistEvent>{};
  for(const auto& group : draft.dates) {
    if(group.changes.empty())
      throw std::invalid_argument{
       "Each membership date must add or remove an Asset"};
    auto datetime = 0.0;
    try {
      datetime = draft.imported ? parse_import_date(group.date)
                                : backtest::parse_candle_datetime(group.date);
    } catch(const std::invalid_argument&) {
      throw std::invalid_argument{std::format(
       "Enter a valid effective date (YYYY-MM-DD): '{}'", group.date)};
    }
    for(const auto& change : group.changes)
      events.push_back({datetime, resolve(change.asset), change.action});
  }
  return {draft.name, std::move(initial), std::move(events)};
}

} // namespace pludux::apps
