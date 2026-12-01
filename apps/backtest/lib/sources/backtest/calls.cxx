module;

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

export module pludux.backtest:calls;

import :table_field_parsing;
import :store_handle;

export namespace pludux::backtest {

struct CallTable {
  std::string name;
  std::vector<std::string> headers;
  std::vector<std::vector<std::string>> rows;

  auto operator==(const CallTable&) const -> bool = default;
};

struct CallColumns {
  std::string datetime;
  std::string asset;
  std::string tag;
};

using CallFields = std::map<std::string, double>;

struct CallRecord {
  double datetime{};
  std::string asset;
  std::string tag;
  CallFields fields;
  AssetStoreHandle asset_handle;

  bool operator==(const CallRecord& other) const noexcept
  {
    return datetime == other.datetime && asset == other.asset &&
           tag == other.tag && asset_handle == other.asset_handle &&
           std::ranges::equal(
            fields, other.fields, [](const auto& left, const auto& right) {
              return left.first == right.first &&
                     (left.second == right.second ||
                      (std::isnan(left.second) && std::isnan(right.second)));
            });
  }
};

using CallRecords = std::vector<CallRecord>;
using CallAssetLinks = std::map<std::string, AssetStoreHandle>;

void normalize_call_records(CallRecords& records);

class Call {
  struct Contents {
    explicit Contents(CallRecords values)
    : records{std::move(values)}
    {
      normalize_call_records(records);
      for(const auto& record : records) {
        for(const auto& [name, _] : record.fields)
          fields[record.tag].insert(name);
      }
    }

    CallRecords records;
    std::map<std::string, std::set<std::string>> fields;
  };

public:
  Call() = default;

  Call(std::string name, CallRecords records)
  : name_{std::move(name)}
  , contents_{std::make_shared<const Contents>(std::move(records))}
  {
  }

  const std::string& name() const noexcept
  {
    return name_;
  }
  void name(std::string name)
  {
    name_ = std::move(name);
  }

  const CallRecords& records() const noexcept
  {
    static const auto empty = CallRecords{};
    return contents_ ? contents_->records : empty;
  }

  const std::set<std::string>& fields_for(const std::string& tag) const noexcept
  {
    static const auto empty = std::set<std::string>{};
    if(contents_) {
      if(const auto found = contents_->fields.find(tag);
         found != contents_->fields.end())
        return found->second;
    }
    return empty;
  }

  bool same_records(const Call& other) const noexcept
  {
    return contents_ == other.contents_ || records() == other.records();
  }

  bool operator==(const Call& other) const noexcept
  {
    return name_ == other.name_ && same_records(other);
  }

private:
  std::string name_;
  std::shared_ptr<const Contents> contents_;
};
using CallFieldNames = std::map<std::string, std::string>;
using CallMappings = std::map<std::string, CallFieldNames>;
using CallImportFields = std::map<std::string, std::vector<std::string>>;

struct CallImportFieldSelection {
  std::vector<std::string> available;
  CallImportFields selected;
};

struct CallRow {
  std::size_t row{};
  std::string tag;
  CallFields fields;
};

using CallsAtCandle = std::map<std::string, CallRow>;
using CallValues = std::map<double, CallsAtCandle>;
using EntryCalls = std::vector<const CallRow*>;

struct CompiledCalls {
  // Setup order, followed by Watchlist Asset order.
  std::vector<std::vector<CallValues>> values;
  std::vector<std::size_t> outside_watchlist;
  std::vector<std::size_t> dangling_assets;
};

} // namespace pludux::backtest

namespace pludux::backtest {
static auto trim_call_text(std::string_view text) -> std::string_view
{
  const auto first = text.find_first_not_of(" \n\t\r");
  if(first == text.npos)
    return {};
  return text.substr(first, text.find_last_not_of(" \n\t\r") - first + 1);
}

static auto call_column(const CallTable& table,
                        const std::string& header,
                        std::string_view field) -> std::size_t
{
  const auto it = std::ranges::find(table.headers, header);
  if(header.empty() || it == table.headers.end() ||
     std::ranges::count(table.headers, header) != 1)
    throw std::invalid_argument{
     std::format("Select a unique CSV column for {}", field)};
  return static_cast<std::size_t>(it - table.headers.begin());
}
} // namespace pludux::backtest

export namespace pludux::backtest {

auto call_import_asset_names(const CallTable& table,
                             const std::string& asset_column)
 -> std::set<std::string>
{
  const auto column = call_column(table, asset_column, "Asset");
  auto names = std::set<std::string>{};
  for(const auto& row : table.rows) {
    const auto name = trim_call_text(row.at(column));
    if(!name.empty())
      names.emplace(name);
  }
  return names;
}

auto call_import_tags(const CallTable& table, const std::string& tag_column)
 -> std::set<std::string>
{
  auto tags = std::set<std::string>{};
  if(tag_column.empty()) {
    if(!table.rows.empty())
      tags.emplace();
    return tags;
  }
  const auto column = call_column(table, tag_column, "Tag");
  for(const auto& row : table.rows)
    tags.emplace(trim_call_text(row.at(column)));
  return tags;
}

void update_call_import_fields(CallImportFieldSelection& fields,
                               const CallTable& table,
                               const CallColumns& mapped,
                               const std::set<std::string>& tags,
                               bool select_new_fields)
{
  auto available = std::vector<std::string>{};
  for(const auto& header : table.headers) {
    if(!header.empty() && header != mapped.datetime && header != mapped.asset &&
       header != mapped.tag && std::ranges::count(table.headers, header) == 1)
      available.push_back(header);
  }

  for(auto& [_, selected] : fields.selected) {
    std::erase_if(selected, [&](const auto& header) {
      return std::ranges::find(available, header) == available.end();
    });
  }
  if(select_new_fields) {
    for(const auto& tag : tags) {
      auto& selected = fields.selected[tag];
      for(const auto& header : available) {
        if(std::ranges::find(fields.available, header) ==
           fields.available.end())
          selected.push_back(header);
      }
    }
  }
  fields.available = std::move(available);
}

auto call_key(const CallRecord& call) noexcept
{
  return std::tuple{call.asset_handle.slot_index(),
                    call.asset_handle.generation(),
                    call.asset_handle.valid() ? std::string_view{}
                                              : std::string_view{call.asset},
                    call.datetime,
                    std::string_view{call.tag}};
}

void validate_call_keys(const CallRecords& calls, bool csv = false)
{
  auto seen = std::map<decltype(call_key(CallRecord{})), std::size_t>{};
  for(std::size_t i = 0; i < calls.size(); ++i) {
    const auto number = i + (csv ? 2 : 1);
    const auto [earlier, unique] = seen.emplace(call_key(calls[i]), number);
    if(!unique)
      throw std::invalid_argument{
       std::format("{} {} and {} have the same Asset, Datetime, and Tag",
                   csv ? "CSV rows" : "Call records",
                   earlier->second,
                   number)};
  }
}

void normalize_call_records(CallRecords& calls)
{
  for(auto& call : calls) {
    if(call.asset.empty() || !std::isfinite(call.datetime))
      throw std::invalid_argument{
       "Each Call Record needs an Asset and Datetime"};
    for(auto& [field, value] : call.fields) {
      if(field.empty())
        throw std::invalid_argument{"Call fields need a name"};
      if(!std::isfinite(value))
        value = std::numeric_limits<double>::quiet_NaN();
    }
  }
  std::ranges::sort(calls, [](const auto& left, const auto& right) {
    return call_key(left) < call_key(right);
  });
  if(std::ranges::adjacent_find(calls, [](const auto& left, const auto& right) {
       return call_key(left) == call_key(right);
     }) != calls.end())
    throw std::invalid_argument{
     "Duplicate Call Record Asset, Datetime, and Tag"};
}

auto import_calls(const CallTable& table,
                  const CallColumns& columns,
                  const CallImportFields& fields,
                  const CallAssetLinks* links = nullptr) -> CallRecords
{
  const auto datetime = call_column(table, columns.datetime, "Datetime");
  const auto asset = call_column(table, columns.asset, "Asset");
  const auto tag = columns.tag.empty()
                    ? std::nullopt
                    : std::optional{call_column(table, columns.tag, "Tag")};
  if(datetime == asset || datetime == tag || asset == tag)
    throw std::invalid_argument{
     "Use different columns for Datetime, Asset, and Tag"};

  auto selected = std::map<std::string, std::vector<std::size_t>>{};
  for(const auto& [name, headers] : fields) {
    auto& indices = selected[name];
    for(const auto& header : headers) {
      const auto index = call_column(table, header, header);
      if(index == datetime || index == asset || index == tag)
        throw std::invalid_argument{
         "The Datetime, Asset, and Tag columns are already mapped"};
      indices.push_back(index);
    }
  }

  auto calls = CallRecords{};
  calls.reserve(table.rows.size());
  for(std::size_t i = 0; i < table.rows.size(); ++i) {
    const auto& row = table.rows[i];
    const auto number = i + 2;
    if(row.size() != table.headers.size())
      throw std::invalid_argument{
       std::format("CSV row {} has the wrong number of columns", number)};
    auto call = CallRecord{.asset = std::string{trim_call_text(row[asset])},
                           .tag = tag ? std::string{trim_call_text(row[*tag])}
                                      : std::string{}};
    if(call.asset.empty())
      throw std::invalid_argument{std::format(
       "CSV row {}, column '{}': blank Asset", number, columns.asset)};
    if(links) {
      const auto link = links->find(call.asset);
      if(link == links->end() || !link->second.valid())
        throw std::invalid_argument{
         std::format("CSV row {}: resolve Asset '{}' before importing",
                     number,
                     call.asset)};
      call.asset_handle = link->second;
    }
    try {
      call.datetime = parse_candle_datetime(trim_call_text(row[datetime]));
    } catch(const std::exception&) {
      throw std::invalid_argument{
       std::format("CSV row {}, column '{}': invalid Datetime '{}'",
                   number,
                   columns.datetime,
                   row[datetime])};
    }
    if(const auto it = selected.find(call.tag); it != selected.end()) {
      for(const auto index : it->second) {
        auto value = std::numeric_limits<double>::quiet_NaN();
        try {
          value = parse_finite_number(trim_call_text(row[index]));
        } catch(const std::invalid_argument&) {
          // A selected field is retained even when the CSV cell has no number.
        }
        call.fields.emplace(table.headers[index], value);
      }
    }
    calls.push_back(std::move(call));
  }
  validate_call_keys(calls, true);
  normalize_call_records(calls);
  return calls;
}

auto compile_calls(const CallRecords& calls,
                   const std::vector<AssetStoreHandle>& watchlist_assets,
                   const std::vector<CallMappings>& setups) -> CompiledCalls
{
  auto indices = std::map<StoreIndex, std::size_t>{};
  for(std::size_t i = 0; i < watchlist_assets.size(); ++i)
    indices.emplace(watchlist_assets[i].slot_index(), i);

  auto result = CompiledCalls{};
  result.values.resize(setups.size(),
                       std::vector<CallValues>(watchlist_assets.size()));
  for(std::size_t i = 0; i < calls.size(); ++i) {
    const auto& call = calls[i];
    if(!call.asset_handle.valid()) {
      result.dangling_assets.push_back(i + 1);
      continue;
    }
    const auto matching = indices.find(call.asset_handle.slot_index());
    if(matching == indices.end() ||
       watchlist_assets[matching->second] != call.asset_handle) {
      result.outside_watchlist.push_back(i + 1);
      continue;
    }
    const auto asset = matching->second;
    for(std::size_t setup = 0; setup < setups.size(); ++setup) {
      auto row = CallRow{.row = i + 1, .tag = call.tag};
      if(const auto aliases = setups[setup].find(call.tag);
         aliases != setups[setup].end()) {
        for(const auto& [name, column] : aliases->second) {
          if(const auto value = call.fields.find(column);
             value != call.fields.end())
            row.fields.emplace(name, value->second);
        }
      }
      result.values[setup][asset][call.datetime].emplace(call.tag,
                                                         std::move(row));
    }
  }
  return result;
}

} // namespace pludux::backtest
