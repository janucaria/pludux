#include <gtest/gtest.h>

#include <cmath>
#include <concepts>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <jsoncons/json.hpp>
#include <jsoncons_ext/jsonschema/jsonschema.hpp>

import pludux.backtest;

#include "single_backtest.hpp"

using namespace pludux;
using namespace pludux::backtest;
using pludux::backtest::test::SingleBacktest;

using SignalOrder = BacktestRunner::PositionRule::SignalOrder;

namespace {

const auto columns = CallColumns{"When", "Ticker", "Tag"};

auto read_calls(const std::string& csv) -> CallTable
{
  auto stream = std::istringstream{csv};
  return read_call_csv(stream, "Desk calls");
}

auto make_asset(std::string name, const std::string& candles) -> Asset
{
  auto asset = Asset{std::move(name)};
  auto stream =
   std::istringstream{"Datetime,Open,High,Low,Close,Volume\n" + candles};
  update_asset_from_csv(asset, stream);
  return asset;
}

auto as_method(StrategyNode node) -> StrategyMethod
{
  auto context = NodeToErasedMethodContext{};
  return node_to_erased_method<BacktestMethodContext>(node, context);
}

auto call_rule(
 StrategyMethod risk = ValueMethod{10.0},
 std::vector<BacktestRunner::PositionRule::StopLossRule> stops = {},
 std::vector<BacktestRunner::PositionRule::TakeProfitRule> targets = {},
 StrategyMethod signal = CallMatchesNode{"buy"},
 SignalOrder order = {OpenMethod{}, 0}) -> BacktestRunner::PositionRule
{
  auto rule =
   BacktestRunner::PositionRule{std::move(signal),
                                {},
                                BooleanMethod<false>{},
                                0,
                                0,
                                std::move(risk),
                                std::move(stops),
                                std::move(order),
                                SignalOrder{OpenMethod{}, 1},
                                StopTargetReferencePrice::AveragePrice,
                                StopTargetReferencePrice::AveragePrice,
                                std::move(targets)};
  return rule;
}

auto call_setup_with_values(CallValues values,
                            BacktestRunner::PositionRule long_rule,
                            BacktestRunner::PositionRule short_rule = {})
 -> BacktestRunner::CompiledStrategy
{
  auto setup = BacktestRunner::CompiledStrategy{
   {}, std::move(long_rule), std::move(short_rule)};
  setup.calls = std::move(values);
  setup.call_table_name = "Desk calls";
  return setup;
}

auto call_setup(std::map<double, CallRow> rows,
                BacktestRunner::PositionRule long_rule,
                BacktestRunner::PositionRule short_rule = {})
 -> BacktestRunner::CompiledStrategy
{
  auto values = CallValues{};
  for(auto& [datetime, row] : rows) {
    row.tag = "buy";
    values[datetime].emplace(row.tag, std::move(row));
  }
  return call_setup_with_values(
   std::move(values), std::move(long_rule), std::move(short_rule));
}

auto fixed_quantity_profile() -> Profile
{
  auto profile =
   Profile{"Profile", PositionSizingNode{FixedQuantityPositionSizing{1.0}}};
  profile.insufficient_cash_policy(InsufficientCashPolicy::Reject);
  return profile;
}

} // namespace

static_assert(std::constructible_from<StrategyNode, CallMatchesNode>);
static_assert(!std::constructible_from<ComparatorNode, CallMatchesNode>);
static_assert(!std::constructible_from<ErasedNode<EntryFilterMethodContext>,
                                       CallMatchesNode>);
static_assert(std::constructible_from<StrategyNode, CallNode>);
static_assert(!std::constructible_from<ComparatorNode, CallNode>);
static_assert(
 !std::constructible_from<ErasedNode<EntryFilterMethodContext>, CallNode>);

static_assert(std::constructible_from<StrategyNode, ExternFieldNode>);
static_assert(!std::constructible_from<ComparatorNode, ExternFieldNode>);
static_assert(!std::constructible_from<ErasedNode<EntryFilterMethodContext>,
                                       ExternFieldNode>);

const auto abc_handle = AssetStoreHandle{0, 1};
const auto xyz_handle = AssetStoreHandle{1, 1};
const auto asset_links = CallAssetLinks{
 {"ABC", abc_handle}, {"ABC.csv", abc_handle}, {"XYZ", xyz_handle}};

TEST(CallDatetimeDisplayTest, UsesTheSharedDateAndTimeFormat)
{
  auto local = std::tm{};
  local.tm_year = 125;
  local.tm_mon = 0;
  local.tm_mday = 29;
  local.tm_isdst = -1;
  EXPECT_EQ(format_candle_datetime(static_cast<double>(std::mktime(&local))),
            "29 Jan 2025");

  local.tm_hour = 14;
  local.tm_min = 30;
  local.tm_isdst = -1;
  EXPECT_EQ(
   format_candle_datetime(static_cast<double>(std::mktime(&local)) + 0.5),
   "29 Jan 2025 14:30");
}

TEST(CallDatetimeDisplayTest, PreservesValuesOutsideTheCalendarRange)
{
  EXPECT_EQ(format_candle_datetime(1e100), "1e+100");
}

TEST(CallCompilerTest, ImportsPerTagFieldsAndCompilesSetupAliases)
{
  const auto table =
   read_calls("When,Ticker,Tag,SL1,SL2,Rating,Target\n"
              "102.25,ABC,Technical,0,91,text,1e999\n"
              "102.25,ABC,Research,garbage,,2,120.12345678912345\n"
              "102.50,XYZ,Sell,garbage,,,\n");
  const auto records =
   import_calls(table,
                columns,
                {{"Technical", {"SL1", "SL2", "Rating", "Target"}},
                 {"Research", {"Rating", "Target"}}},
                &asset_links);
  ASSERT_EQ(records.size(), 3U);
  EXPECT_EQ(call_import_tags(table, "Tag"),
            (std::set<std::string>{"Research", "Sell", "Technical"}));
  const auto& technical = records[1];
  const auto& research = records[2];
  ASSERT_EQ(technical.tag, "Technical");
  ASSERT_EQ(research.tag, "Research");
  EXPECT_EQ(technical.fields.at("SL1"), 0);
  EXPECT_TRUE(std::isnan(technical.fields.at("Rating")));
  EXPECT_TRUE(std::isnan(technical.fields.at("Target")));
  EXPECT_EQ(research.fields.at("Target"), 120.12345678912345);
  EXPECT_FALSE(research.fields.contains("SL1"));
  EXPECT_TRUE(records[0].fields.empty());

  const auto compiled = compile_calls(
   records,
   {abc_handle},
   {{{"Technical", {{"stop", "SL1"}}}}, {{"Technical", {{"stop", "SL2"}}}}});
  EXPECT_EQ(compiled.outside_watchlist.size(), 1U);
  EXPECT_EQ(compiled.values[0][0].at(102.25).at("Technical").fields.at("stop"),
            0);
  EXPECT_EQ(compiled.values[1][0].at(102.25).at("Technical").fields.at("stop"),
            91);
  EXPECT_TRUE(compiled.values[0][0].at(102.25).at("Research").fields.empty());
}

TEST(CallCompilerTest, SortsLatestFirstAndPreservesCsvOrderForTies)
{
  const auto table = read_calls("When,Ticker,Tag\n"
                                "10,XYZ,z\n"
                                "2,ABC,early\n"
                                "10,ABC,z\n"
                                "10.0,ABC,a\n");
  const auto records = import_calls(table, columns, {}, &asset_links);
  ASSERT_EQ(records.size(), 4U);
  EXPECT_DOUBLE_EQ(records[0].datetime, 10.0);
  EXPECT_DOUBLE_EQ(records[1].datetime, 10.0);
  EXPECT_DOUBLE_EQ(records[2].datetime, 10.0);
  EXPECT_DOUBLE_EQ(records[3].datetime, 2.0);
  EXPECT_EQ(records[0].asset_handle, xyz_handle);
  EXPECT_EQ(records[1].asset_handle, abc_handle);
  EXPECT_EQ(records[1].tag, "z");
  EXPECT_EQ(records[2].tag, "a");
  const auto call = Call{"Signals", records};
  EXPECT_EQ(call.records(), records);
}

TEST(CallCompilerTest, DeduplicatesExactKeysAndValidatesLookupInputs)
{
  const auto repeated =
   read_calls("When,Ticker,Tag\n1,ABC,buy\n1,ABC,sell\n1.0,ABC,buy\n");
  try {
    import_calls(repeated, columns, {});
    FAIL() << "Duplicate Call accepted";
  } catch(const std::invalid_argument& error) {
    EXPECT_NE(std::string{error.what()}.find("rows 2 and 4"),
              std::string::npos);
  }
  EXPECT_THROW(
   (Call{
    "Duplicate",
    {{1, "ABC", "buy", {}}, {1, "ABC", "sell", {}}, {1, "ABC", "buy", {}}}}),
   std::invalid_argument);
  EXPECT_THROW(
   import_calls(read_calls("When,Ticker,Tag\nbad,ABC,buy\n"), columns, {}),
   std::invalid_argument);

  EXPECT_THROW(
   import_calls(read_calls("When,Ticker,Tag\n1,,buy\n"), columns, {}),
   std::invalid_argument);
}

TEST(CallCompilerTest, ReportsCsvRowsThatResolveToTheSameKey)
{
  const auto table = read_calls("When,Ticker,Tag\n"
                                "2,XYZ,buy\n"
                                "1,ABC.csv,buy\n"
                                "1,ABC,buy\n");
  EXPECT_EQ(call_import_asset_names(table, "Ticker"),
            (std::set<std::string>{"ABC", "ABC.csv", "XYZ"}));
  try {
    import_calls(table, columns, {}, &asset_links);
    FAIL() << "Expected a duplicate resolved Asset, Datetime, and Tag";
  } catch(const std::invalid_argument& error) {
    EXPECT_NE(std::string{error.what()}.find("CSV rows 3 and 4"),
              std::string::npos);
  }
}

TEST(CallCompilerTest, OptionalTagAndBlankCellsUseTheUntaggedGroup)
{
  const auto table = read_calls("When,Ticker,Stop\n1,ABC,0\n2,ABC,90\n");
  EXPECT_EQ(call_import_tags(table, ""), (std::set<std::string>{""}));
  const auto without_column =
   import_calls(table, CallColumns{"When", "Ticker", {}}, {{"", {"Stop"}}});
  ASSERT_EQ(without_column.size(), 2U);
  EXPECT_EQ(without_column[0].tag, "");
  EXPECT_DOUBLE_EQ(without_column[1].fields.at("Stop"), 0);

  const auto mixed =
   read_calls("When,Ticker,Tag,Stop\n1,ABC,,90\n1,ABC,Buy,91\n");
  EXPECT_EQ(call_import_tags(mixed, "Tag"), (std::set<std::string>{"", "Buy"}));
  const auto records = import_calls(mixed, columns, {{"", {"Stop"}}});
  ASSERT_EQ(records.size(), 2U);
  EXPECT_DOUBLE_EQ(records[0].fields.at("Stop"), 90);
  EXPECT_TRUE(records[1].fields.empty());
  EXPECT_THROW(
   import_calls(read_calls("When,Ticker,Tag\n1,ABC,\n1,ABC, \n"), columns, {}),
   std::invalid_argument);
}

TEST(CallCompilerTest, NewImportSelectsEligibleFieldsForEveryTag)
{
  const auto table = CallTable{
   "Example",
   {"When", "Ticker", "Tag", "Stop", "Score", "Duplicate", "Duplicate", ""},
   {{"1", "ABC", "Buy", "90", "2", "", "", ""},
    {"2", "ABC", "", "92", "", "", "", ""}}};
  const auto tags = call_import_tags(table, columns.tag);
  auto fields = CallImportFieldSelection{};
  update_call_import_fields(fields, table, columns, tags, true);
  const auto eligible = std::vector<std::string>{"Stop", "Score"};
  EXPECT_EQ(fields.available, eligible);
  EXPECT_EQ(fields.selected.at("Buy"), eligible);
  EXPECT_EQ(fields.selected.at(""), eligible);

  std::erase(fields.selected.at("Buy"), "Score");
  const auto records = import_calls(table, columns, fields.selected);
  ASSERT_EQ(records.size(), 2U);
  EXPECT_FALSE(records[1].fields.contains("Score"));
  EXPECT_TRUE(std::isnan(records[0].fields.at("Score")));

  const auto remapped = CallColumns{"When", "Stop", "Tag"};
  update_call_import_fields(fields, table, remapped, tags, true);
  EXPECT_EQ(fields.selected.at("Buy"), (std::vector<std::string>{"Ticker"}));
  EXPECT_EQ(fields.selected.at(""),
            (std::vector<std::string>{"Score", "Ticker"}));

  auto replacement = CallImportFieldSelection{};
  update_call_import_fields(replacement, table, columns, tags, false);
  EXPECT_EQ(replacement.available, eligible);
  EXPECT_TRUE(replacement.selected.empty());
}

TEST(CallRunnerTest, EmptyTagMatchesOnlyUntaggedAndPinsItsField)
{
  const auto asset = make_asset("ABC",
                                "1,100,100,100,100,1\n"
                                "2,101,101,101,101,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto records = import_calls(
   read_calls("When,Ticker,Tag,Risk\n1,ABC,Buy,30\n2,ABC,,7\n2,ABC,Buy,20\n"),
   columns,
   {{"", {"Risk"}}, {"Buy", {"Risk"}}},
   &asset_links);
  auto compiled =
   compile_calls(records,
                 {abc_handle},
                 {{{"", {{"risk", "Risk"}}}, {"Buy", {{"risk", "Risk"}}}}});
  auto setup = call_setup_with_values(
   std::move(compiled.values[0][0]),
   call_rule(CallNode{"", "risk"}, {}, {}, CallMatchesNode{""}));
  auto runner = SingleBacktest{asset, market, broker, profile, {setup}, 1'000};
  auto results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};
  runner.run(results, timeline);
  runner.run(results, timeline);
  EXPECT_FALSE(timeline.open_position(0));
  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->risk_distance(), 7);
}

TEST(CallCompilerTest, MatchesExactFractionalTimestampsAndAssetIdentity)
{
  const auto asset =
   make_asset("ABC.csv", "2026-01-06T11:30:01.25,100,100,100,100,1\n");
  const auto rows =
   import_calls(read_calls("When,Ticker,Tag,Field\n"
                           "2026-01-06T11:30:01.25,ABC.csv,buy,\n"
                           "2026-01-06T11:30:01.25,XYZ,buy,12\n"
                           "2026-01-06T11:30:01.75,ABC.csv,buy,15\n"),
                columns,
                {{"buy", {"Field"}}},
                &asset_links);
  const auto compiled =
   compile_calls(rows, {abc_handle}, {{{"buy", {{"value", "Field"}}}}});
  ASSERT_EQ(compiled.outside_watchlist.size(), 1U);
  const auto& values = compiled.values[0][0];
  EXPECT_TRUE(std::isnan(
   values.at(asset.get_snapshot(0).datetime()).at("buy").fields.at("value")));
  EXPECT_DOUBLE_EQ(values.at(asset.get_snapshot(0).datetime() + .5)
                    .at("buy")
                    .fields.at("value"),
                   15);
}

TEST(CallStrategyTest, RoundTripsCallMatchesAndFieldThroughStrategySchema)
{
  auto entry = Strategy::Entry{CallMatchesNode{"buy"}, OpenNode{}, 0};
  auto position = Strategy::Position{};
  position.entry(std::move(entry));
  position.take_profits(
   {Strategy::TakeProfit{true,
                         CallNode{"buy",
                                  "target",
                                  CallNode::Representation::Decimal,
                                  CallNode::Source::CurrentCandle}}});
  const auto strategy =
   Strategy{"Strategy with Calls", {}, std::move(position), {}, {}};
  const auto serialized = stringify_strategy(strategy);
  const auto loaded = parse_strategy("Strategy with Calls", serialized);

  EXPECT_EQ(loaded, strategy);
  const auto document = jsoncons::ojson::parse(serialized);
  EXPECT_EQ(document.at("positions")
             .at("long")
             .at("entry")
             .at("signal")
             .at("method")
             .as<std::string>(),
            "CALL.MATCHES");
  EXPECT_FALSE(
   document.at("positions").at("long").at("entry").contains("source"));
  EXPECT_EQ(document.at("positions")
             .at("long")
             .at("takeProfits")
             .at("rules")
             .at(0)
             .at("targetPrice")
             .at("method")
             .as<std::string>(),
            "CALL.FIELD");
  auto schema_stream = std::ifstream{
   std::filesystem::path{PLUDUX_BACKTEST_SAMPLE_DIR}.parent_path() / "schemas" /
   "pludux.backtest.strategy.v1-draft.json"};
  const auto schema = jsoncons::jsonschema::make_json_schema(
   jsoncons::ojson::parse(schema_stream));
  EXPECT_NO_THROW(schema.validate(document));

  EXPECT_EQ(document.at("positions")
             .at("long")
             .at("entry")
             .at("signal")
             .at("params")
             .at("tag")
             .as<std::string>(),
            "buy");
  for(const auto* expression : {R"("CALL.MATCHES")",
                                R"({"method":"CALL.MATCHES"})",
                                R"({"method":"CALL.MATCHES","params":{}})"}) {
    auto untagged = document;
    auto& side = untagged.at("positions").at("long");
    side.at("entry")["signal"] = jsoncons::ojson::parse(expression);
    side.at("takeProfits")
     .at("rules")
     .at(0)
     .at("targetPrice")
     .at("params")
     .erase("tag");
    EXPECT_NO_THROW(schema.validate(untagged));
    const auto parsed = parse_strategy("Untagged", untagged.to_string());
    const auto* match =
     node_cast<CallMatchesNode>(parsed.long_position().entry().signal());
    ASSERT_TRUE(match);
    EXPECT_TRUE(match->tag.empty());
    const auto* target = node_cast<CallNode>(
     parsed.long_position().take_profits().at(0).target_price());
    ASSERT_TRUE(target);
    EXPECT_TRUE(target->tag().empty());
  }
}

TEST(CallRunnerTest, StrategyOpenBoundUsesCurrentOpenAndDoesNotRetry)
{
  const auto asset = make_asset("ABC",
                                "1,100,100,100,100,1\n"
                                "2,110,115,95,100,1\n"
                                "3,100,100,100,100,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  auto runner = SingleBacktest{
   asset,
   market,
   broker,
   profile,
   {call_setup({{2, CallRow{.row = 2, .fields = {{"entry high", 105}}}}},
               call_rule(ValueMethod{10.0},
                         {},
                         {},
                         as_method(LogicalAndNode<BacktestMethodContext>{
                          CallMatchesNode{"buy"},
                          LessEqualNode<BacktestMethodContext>{
                           OpenNode{}, CallNode{"buy", "entry high"}}})))},
   1'000};
  auto series_results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};

  runner.run(series_results, timeline);
  runner.run(series_results, timeline);
  runner.run(series_results, timeline);

  ASSERT_EQ(timeline.size(), 3U);
  EXPECT_FALSE(timeline.open_position(0));
  EXPECT_FALSE(timeline.open_position(1));
  EXPECT_FALSE(timeline.open_position(2));
  EXPECT_TRUE(timeline.position_sizing_decisions(1).empty());
  EXPECT_TRUE(timeline.position_sizing_decisions(2).empty());
}

TEST(CallRunnerTest, BindsOpeningRowToRiskAndExitsForEntirePosition)
{
  const auto asset = make_asset("ABC",
                                "1,90,92,90,92,1\n"
                                "2,100,105,99,103,1\n"
                                "3,104,108,96,105,1\n"
                                "4,121,121,121,121,1\n"
                                "5,120,120,120,120,1\n");
  const auto table = read_calls("When,Ticker,Tag,Risk,Stop,Target\n"
                                "2,ABC,buy,5.5,95,120\n"
                                "3,ABC,buy,2,103,106\n");
  const auto records = import_calls(
   table, columns, {{"buy", {"Risk", "Stop", "Target"}}}, &asset_links);
  const auto compiled = compile_calls(
   records,
   {abc_handle},
   {{{"buy", {{"risk", "Risk"}, {"stop", "Stop"}, {"target", "Target"}}}}});
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  auto setup = call_setup_with_values(
   compiled.values.at(0).at(0),
   call_rule(
    as_method(CallNode{
     "buy", "risk", NumericInputNode::ValueRepresentation::SignedInteger}),
    {BacktestRunner::PositionRule::StopLossRule{
     as_method(CallNode{"buy", "stop"}), true}},
    {BacktestRunner::PositionRule::TakeProfitRule{
     as_method(CallNode{"buy", "target"}), true}}),
   BacktestRunner::PositionRule{
    as_method(
     GreaterEqualNode<BacktestMethodContext>{CloseNode{}, ValueNode{120}}),
    {},
    BooleanMethod<false>{},
    0,
    0,
    ValueMethod{9.0},
    {},
    SignalOrder{OpenMethod{}, 1}});
  setup.series_methods.set("opening target",
                           as_method(CallNode{"buy", "target"}));
  auto runner = SingleBacktest{asset, market, broker, profile, {setup}, 1'000};
  auto series_results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};

  for(auto bar = std::size_t{}; bar < asset.size(); ++bar) {
    runner.run(series_results, timeline);
  }

  ASSERT_EQ(timeline.size(), 5U);
  EXPECT_FALSE(timeline.open_position(0));
  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->entry_price(), 100);
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->risk_distance(), 5);
  ASSERT_TRUE(timeline.open_position(2));
  ASSERT_EQ(timeline.open_position(2)->take_profit_levels().size(), 1U);
  EXPECT_DOUBLE_EQ(
   timeline.open_position(2)->take_profit_levels().front().price(), 120);
  EXPECT_TRUE(timeline.closed_trades(2).empty());
  ASSERT_EQ(timeline.closed_trades(3).size(), 1U);
  EXPECT_DOUBLE_EQ(timeline.closed_trades(3).front().exit_price(), 121);
  ASSERT_TRUE(timeline.open_position(4));
  EXPECT_DOUBLE_EQ(timeline.open_position(4)->position_size(), -1);
  const auto targets =
   series_results.front().results(std::string{"opening target"});
  ASSERT_TRUE(targets);
  EXPECT_DOUBLE_EQ(targets->get().at(2), 120);
  EXPECT_TRUE(std::isnan(targets->get().at(3)));
  EXPECT_TRUE(std::isnan(targets->get().at(4)));
}

TEST(CallRunnerTest, MarketDataInOpenCallSizingUsesPreviousCompletedCandle)
{
  const auto asset =
   make_asset("ABC", "1,70,75,70,75,1\n2,100,125,100,120,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  auto runner = SingleBacktest{
   asset,
   market,
   broker,
   profile,
   {call_setup({{2, CallRow{.row = 2}}}, call_rule(CloseMethod{}))},
   1'000};
  auto series_results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};

  runner.run(series_results, timeline);
  runner.run(series_results, timeline);

  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->entry_price(), 100);
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->risk_distance(), 75);
}

TEST(CallRunnerTest, UsesNormalSignalOrderWhenOpposingEntriesQualify)
{
  const auto asset =
   make_asset("ABC", "1,100,100,100,100,1\n2,110,110,110,110,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto signal_long = call_rule(
   ValueMethod{10.0},
   {},
   {},
   as_method(GreaterThanNode<BacktestMethodContext>{CloseNode{}, ValueNode{0}}),
   {OpenMethod{}, 1});
  auto setup = call_setup(
   {{2, CallRow{.row = 2, .fields = {{"risk", 7}}}}}, signal_long, call_rule());
  setup.series_methods.set("call risk", as_method(CallNode{"buy", "risk"}));
  auto runner =
   SingleBacktest{asset, market, broker, profile, {std::move(setup)}, 1'000};
  auto series_results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};
  runner.run(series_results, timeline);
  runner.run(series_results, timeline);

  EXPECT_FALSE(timeline.open_position(0));
  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->position_size(), 1);
  ASSERT_EQ(timeline.position_sizing_decisions(1).size(), 1U);
  EXPECT_FALSE(timeline.position_sizing_decisions(1).front().call_row);
  const auto observed = series_results[0].results(std::string{"call risk"});
  ASSERT_TRUE(observed);
  EXPECT_TRUE(std::isnan(observed->get().at(1)));
}

TEST(CallPortfolioTest, OverlappingCallsCompeteForPortfolioCash)
{
  const auto first =
   make_asset("ABC", "1,100,100,100,100,1\n2,100,100,100,100,1\n");
  const auto second = make_asset("XYZ",
                                 "1,100,100,100,100,1\n"
                                 "2,100,100,100,100,1\n"
                                 "3,120,120,120,120,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto run = [&](const Asset& asset, StoreIndex slot) {
    return PortfolioRunner::BacktestRun{
     SystemStoreHandle{1, 1},
     AssetStoreHandle{slot, 1},
     BacktestRunner{
      asset,
      market,
      broker,
      profile,
      {call_setup({{2, CallRow{.row = slot + 1, .fields = {{"target", 115}}}}},
                  call_rule(ValueMethod{10.0},
                            {},
                            {BacktestRunner::PositionRule::TakeProfitRule{
                             as_method(CallNode{"buy", "target"}), true}}))},
      100}};
  };
  auto runner = PortfolioRunner{100, 2, 2, {run(first, 1), run(second, 2)}};
  auto results = PortfolioResults{};

  ASSERT_EQ(runner.run_batch(results, 10), 3U);

  ASSERT_EQ(results.backtests().size(), 2U);
  EXPECT_TRUE(results.backtests()[0].timeline().open_position(1));
  const auto& rejected = results.backtests()[1].timeline();
  EXPECT_FALSE(rejected.open_position(1));
  ASSERT_EQ(rejected.trade_events(1).size(), 1U);
  EXPECT_TRUE(rejected.trade_events(1).front().is_rejected());
  EXPECT_TRUE(rejected.strategy_state(1, 0).strategy_open_position);
  EXPECT_FALSE(rejected.strategy_state(2, 0).strategy_open_position);
  EXPECT_EQ(rejected.strategy_state(2, 0).strategy_closed_positions.size(), 1U);
  EXPECT_TRUE(rejected.closed_trades(2).empty());
}

TEST(CallPortfolioTest, LinkedCallEntersOnlyAfterTheAssetJoinsTheWatchlist)
{
  const auto asset = make_asset("ABC.csv",
                                "2026-01-05,100,100,100,100,1\n"
                                "2026-01-06,80,80,80,80,1\n"
                                "2026-01-07,100,100,100,100,1\n");
  const auto table = read_calls("When,Ticker,Tag\n"
                                "2026-01-05,ABC,buy\n"
                                "2026-01-07,ABC,buy\n");
  const auto records = import_calls(table, columns, {}, &asset_links);
  const auto compiled = compile_calls(records, {abc_handle}, {{}});
  const auto setup = call_setup_with_values(
   compiled.values.at(0).at(0),
   call_rule(ValueMethod{10.0}, {{ValueMethod{90.0}, true}}));
  const auto system = SystemStoreHandle{1, 1};
  const auto watchlist = Watchlist{"Membership",
                                   {},
                                   {{parse_candle_datetime("2026-01-07"),
                                     abc_handle,
                                     WatchlistEventAction::Add}}};
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  auto runner = PortfolioRunner{
   1'000,
   10,
   10,
   {{system,
     abc_handle,
     BacktestRunner{asset, market, broker, profile, {setup}, 1'000}}},
   {},
   IntrabarPath::CandleDirection,
   {{system, watchlist}}};
  auto results = PortfolioResults{};

  ASSERT_EQ(runner.run_batch(results, 3), 3U);
  const auto& timeline = results.backtests().front().timeline();
  EXPECT_FALSE(timeline.open_position(0));
  EXPECT_TRUE(timeline.open_position(2));
}

TEST(CallRunnerTest, OpenWithZeroLookbackUsesExecutionCandleClose)
{
  const auto asset = make_asset("ABC", "1,90,92,89,91,1\n2,100,102,99,101,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  auto setup = call_setup(
   {{1, CallRow{.row = 2}}, {2, CallRow{.row = 3}}},
   call_rule(
    ValueMethod{10.0},
    {},
    {},
    as_method(LogicalAndNode<BacktestMethodContext>{
     CallMatchesNode{"buy"},
     GreaterThanNode<BacktestMethodContext>{CloseNode{}, ValueNode{100.5}}})));
  auto runner = SingleBacktest{asset, market, broker, profile, {setup}, 1000};
  auto results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};
  runner.run(results, timeline);
  runner.run(results, timeline);
  EXPECT_FALSE(timeline.open_position(0));
  EXPECT_TRUE(timeline.position_sizing_decisions(0).empty());
  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->entry_price(), 100);
}

TEST(CallRunnerTest, ExternalFieldReadsOnlyThePrecedingCandleAtCallOpen)
{
  const auto asset =
   make_asset("BBCA", "1,100,100,100,100,1\n2,110,110,110,110,1\n");
  const auto reference =
   make_asset("IHSG", "1,10,10,10,10,1\n2,30,30,30,30,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  auto data = std::make_shared<ExternalAssetData>();
  data->add_field("market", "CLOSE", reference);
  auto setup =
   call_setup({{1, CallRow{.row = 2}}, {2, CallRow{.row = 3}}},
              call_rule(as_method(ExternFieldNode{"market", "CLOSE"}),
                        {},
                        {},
                        as_method(LogicalAndNode<BacktestMethodContext>{
                         CallMatchesNode{"buy"},
                         GreaterThanNode<BacktestMethodContext>{
                          ExternFieldNode{"market", "CLOSE"}, ValueNode{0}}}),
                        {OpenMethod{}, 1}));
  auto runner = SingleBacktest{
   asset, market, broker, profile, {std::move(setup)}, 1000, data};
  auto results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};

  runner.run(results, timeline);
  runner.run(results, timeline);

  EXPECT_FALSE(timeline.open_position(0));
  EXPECT_TRUE(timeline.position_sizing_decisions(0).empty());
  const auto position = timeline.open_position(1);
  ASSERT_TRUE(position);
  EXPECT_DOUBLE_EQ(position->entry_price(), 110);
  EXPECT_DOUBLE_EQ(position->risk_distance(), 10);
}

TEST(CallRunnerTest, KeepsOriginalRowAcrossPyramidAndPartialTarget)
{
  const auto asset = make_asset(
   "ABC", "1,100,100,100,100,1\n2,100,111,100,105,1\n3,102,105,101,104,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  auto rule = BacktestRunner::PositionRule{
   CallMatchesNode{"buy"},
   {},
   BooleanMethod<true>{},
   2,
   0,
   SeriesMethod{"bound risk"},
   {},
   SignalOrder{OpenMethod{}, 0},
   SignalOrder{OpenMethod{}, 1},
   StopTargetReferencePrice::AveragePrice,
   StopTargetReferencePrice::AveragePrice,
   {{as_method(CallNode{"buy", "target"}), true, 0.5}}};
  auto setup = call_setup(
   {{1, CallRow{.row = 2, .fields = {{"risk", 5}, {"target", 110}}}},
    {2, CallRow{.row = 3, .fields = {{"risk", 20}, {"target", 150}}}}},
   rule);
  setup.series_methods.set("bound risk", as_method(CallNode{"buy", "risk"}));
  auto runner = SingleBacktest{asset, market, broker, profile, {setup}, 1000};
  auto results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};
  for(std::size_t i = 0; i < asset.size(); ++i)
    runner.run(results, timeline);
  ASSERT_TRUE(timeline.open_position(0));
  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->risk_distance(), 5);
  ASSERT_EQ(timeline.trade_events(1).size(), 2U);
  EXPECT_DOUBLE_EQ(timeline.trade_events(1)[0].price(), 100);
  EXPECT_DOUBLE_EQ(timeline.trade_events(1)[1].price(), 110);
  const auto values = results[0].results(std::string{"bound risk"});
  ASSERT_TRUE(values);
  EXPECT_DOUBLE_EQ(values->get().at(2), 5);
}

TEST(CallPortfolioTest, SizingSeesFreshOpeningMarksAndStaleLastClose)
{
  const auto held =
   make_asset("ABC", "1,100,100,100,100,1\n2,110,150,110,150,1\n");
  const auto stale = make_asset("DEF", "1,100,105,100,105,1\n");
  const auto fresh = make_asset("XYZ", "2,10,10,10,10,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto fixed = fixed_quantity_profile();
  const auto fraction =
   Profile{"Percent", PositionSizingNode{EquityFractionPositionSizing{0.2}}};
  const auto run = [&](const Asset& asset,
                       StoreIndex slot,
                       const Profile& profile,
                       double time) {
    return PortfolioRunner::BacktestRun{
     {1, 1},
     {slot, 1},
     BacktestRunner{
      asset,
      market,
      broker,
      profile,
      {call_setup({{time, CallRow{.row = 2}}}, call_rule(ValueMethod{1.0}))},
      1000}};
  };
  auto runner = PortfolioRunner{1000,
                                3,
                                3,
                                {run(fresh, 1, fraction, 2),
                                 run(held, 2, fixed, 1),
                                 run(stale, 3, fixed, 1)}};
  auto results = PortfolioResults{};
  runner.run_batch(results, 10);
  const auto& decisions =
   results.backtests()[0].timeline().position_sizing_decisions(0);
  ASSERT_EQ(decisions.size(), 1U);
  ASSERT_TRUE(decisions.front().requested_quantity);
  EXPECT_NEAR(*decisions.front().requested_quantity, 1015.0 * 0.2 / 10.0, 1e-8);
}

TEST(CallStrategyTest, ConvertsNumberFormatsAndDistinguishesMissingFromZero)
{
  using Format = NumericInputNode::ValueRepresentation;
  const auto asset = make_asset("ABC", "1,100,100,100,100,1\n");
  const auto row =
   CallRow{.row = 2,
           .tag = "buy",
           .fields = {{"number", -3.75}, {"zero", 0}, {"bad", NAN}}};
  auto series = StrategyMethodRegistry{};
  auto results = SeriesEvaluationResults{};
  const auto account = BacktestAccountState{};
  const auto owner = EntryCalls{&row};
  const auto ctx =
   BacktestMethodContext{series, results, 0, account, 0, &owner};
  const auto snapshot = asset.get_snapshot(0);
  EXPECT_DOUBLE_EQ(
   evaluate_series_method(CallNode{"buy", "number"}, snapshot, ctx), -3.75);
  EXPECT_DOUBLE_EQ(
   evaluate_series_method(
    CallNode{"buy", "number", Format::SignedInteger}, snapshot, ctx),
   -3);
  EXPECT_DOUBLE_EQ(
   evaluate_series_method(
    CallNode{"buy", "number", Format::UnsignedInteger}, snapshot, ctx),
   0);
  EXPECT_DOUBLE_EQ(
   evaluate_series_method(CallNode{"buy", "zero"}, snapshot, ctx), 0);
  EXPECT_TRUE(std::isnan(
   evaluate_series_method(CallNode{"buy", "missing"}, snapshot, ctx)));
}

TEST(CallRunnerTest, FilteredMainActivatesAlternateWithItsOwnCallMapping)
{
  const auto asset = make_asset("ABC", "1,100,100,100,100,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto make_setup = [](double risk) {
    return call_setup({{1, CallRow{.row = 2, .fields = {{"risk", risk}}}}},
                      call_rule(as_method(CallNode{"buy", "risk"})));
  };
  auto main = make_setup(3);
  main.entry_filter = BooleanMethod<false>{};
  auto alternate = make_setup(7);
  alternate.alternate_activation = AlternateStrategyActivation::Failsafe;
  auto runner =
   SingleBacktest{asset, market, broker, profile, {main, alternate}, 1000};
  auto results = std::vector<SeriesEvaluationResults>(2);
  auto timeline = BacktestTimeline{};
  runner.run(results, timeline);
  EXPECT_TRUE(timeline.strategy_state(0, 0).entry_filtered_position);
  ASSERT_TRUE(timeline.open_position(0));
  EXPECT_DOUBLE_EQ(timeline.open_position(0)->risk_distance(), 7);
  ASSERT_EQ(timeline.trade_events(0).size(), 1U);
  EXPECT_EQ(timeline.trade_events(0).front().strategy_index(), 1U);
}

TEST(CallPortfolioTest, ComparatorRanksCallsUsingPreviousCompletedCandle)
{
  const auto first =
   make_asset("ABC", "1,100,100,80,80,1\n2,100,130,100,130,1\n");
  const auto second =
   make_asset("XYZ", "1,100,120,100,120,1\n2,100,100,70,70,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto run = [&](const Asset& asset, StoreIndex slot) {
    return PortfolioRunner::BacktestRun{
     {1, 1},
     {slot, 1},
     BacktestRunner{asset,
                    market,
                    broker,
                    profile,
                    {call_setup({{2, CallRow{.row = 2}}}, call_rule())},
                    1000}};
  };
  auto runner =
   PortfolioRunner{1000,
                   1,
                   1,
                   {run(first, 1), run(second, 2)},
                   {PortfolioEntryComparator{
                    CloseNode{}, PortfolioEntryComparatorOrder::HigherFirst}}};
  auto results = PortfolioResults{};
  runner.run_batch(results, 10);
  EXPECT_FALSE(results.backtests()[0].timeline().open_position(1));
  EXPECT_TRUE(results.backtests()[1].timeline().open_position(1));
}

TEST(CallRunnerTest, FirstCandleSignalCanCompareKnownOpenWithCallField)
{
  const auto asset = make_asset("ABC", "1,100,110,95,108,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto signal = as_method(AllOfNode<BacktestMethodContext>{
   CallMatchesNode{"buy"},
   LessEqualNode<BacktestMethodContext>{OpenNode{},
                                        CallNode{"buy", "entry high"}}});
  const auto setup =
   call_setup({{1, CallRow{.row = 2, .fields = {{"entry high", 100}}}}},
              call_rule(ValueMethod{10.0}, {}, {}, signal));
  auto runner = SingleBacktest{asset, market, broker, profile, {setup}, 1'000};
  auto results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};

  runner.run(results, timeline);

  ASSERT_TRUE(timeline.open_position(0));
  EXPECT_DOUBLE_EQ(timeline.open_position(0)->entry_price(), 100);
  ASSERT_EQ(timeline.position_sizing_decisions(0).size(), 1U);
  EXPECT_EQ(timeline.position_sizing_decisions(0).front().call_row, 2U);
}

TEST(CallRunnerTest, OnlyQualifyingBooleanBranchesAttachTheCallRow)
{
  using Context = BacktestMethodContext;
  const auto asset =
   make_asset("ABC", "1,100,100,100,100,1\n2,102,104,101,104,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto cases = std::vector<std::pair<StrategyNode, bool>>{
   {LogicalOrNode<Context>{CallMatchesNode{"buy"}, TrueNode{}}, true},
   {LogicalOrNode<Context>{TrueNode{}, CallMatchesNode{"buy"}}, true},
   {AnyOfNode<Context>{TrueNode{}, CallMatchesNode{"buy"}}, true},
   {LogicalNotNode<Context>{StrategyNode{
     NoneOfNode<Context>{FalseNode{}, CallMatchesNode{"buy"}}}},
    true},
   {NoneOfNode<Context>{CallMatchesNode{"other"}, FalseNode{}}, false},
   {AtLeastNOfNode<Context>{
     2, {TrueNode{}, TrueNode{}, CallMatchesNode{"buy"}}},
    true},
   {LogicalNotNode<Context>{StrategyNode{AtLeastNOfNode<Context>{
     2, {TrueNode{}, LogicalNotNode<Context>{CallMatchesNode{"buy"}}}}}},
    true},
   {AtLeastNOfNode<Context>{0, {CallMatchesNode{"buy"}}}, false},
   {LogicalNotNode<Context>{
     AtLeastNOfNode<Context>{2, {CallMatchesNode{"buy"}}}},
    false},
   {AtMostNOfNode<Context>{
     0, {LogicalNotNode<Context>{CallMatchesNode{"buy"}}, FalseNode{}}},
    true},
   {LogicalNotNode<Context>{AtMostNOfNode<Context>{
     1, {TrueNode{}, CallMatchesNode{"buy"}}}},
    true},
   {AtMostNOfNode<Context>{1, {CallMatchesNode{"buy"}}}, false},
   {ExactlyNOfNode<Context>{
     0, {LogicalNotNode<Context>{CallMatchesNode{"buy"}}}},
    true},
   {LogicalNotNode<Context>{ExactlyNOfNode<Context>{
     1, {TrueNode{}, CallMatchesNode{"buy"}}}},
    true},
   {LogicalNotNode<Context>{ExactlyNOfNode<Context>{
     1, {FalseNode{}, LogicalNotNode<Context>{CallMatchesNode{"buy"}}}}},
    true},
   {LogicalNotNode<Context>{ExactlyNOfNode<Context>{
     2, {CallMatchesNode{"buy"}}}},
    false},
   {LogicalNotNode<Context>{
     StrategyNode{LogicalNotNode<Context>{CallMatchesNode{"buy"}}}},
    true},
   {LogicalOrNode<Context>{
     LogicalAndNode<Context>{CallMatchesNode{"buy"}, FalseNode{}}, TrueNode{}},
    false}};

  for(std::size_t index = 0; index < cases.size(); ++index) {
    SCOPED_TRACE(index);
    const auto& [signal, attach] = cases[index];
    auto setup =
     call_setup({{1, CallRow{.row = 2, .fields = {{"target", 120}}}},
                 {2, CallRow{.row = 3, .fields = {{"target", 130}}}}},
                call_rule(ValueMethod{10.0}, {}, {}, as_method(signal)));
    setup.series_methods.set("call target",
                             as_method(CallNode{"buy", "target"}));
    auto runner =
     SingleBacktest{asset, market, broker, profile, {setup}, 1'000};
    auto results = std::vector<SeriesEvaluationResults>(1);
    auto timeline = BacktestTimeline{};

    runner.run(results, timeline);
    runner.run(results, timeline);

    ASSERT_TRUE(timeline.open_position(1));
    const auto decisions = timeline.position_sizing_decisions(0);
    ASSERT_EQ(decisions.size(), 1U);
    const auto values = results[0].results(std::string{"call target"});
    ASSERT_TRUE(values);
    if(attach) {
      EXPECT_EQ(decisions.front().call_row, 2U);
      EXPECT_DOUBLE_EQ(values->get().at(1), 120);
    } else {
      EXPECT_FALSE(decisions.front().call_row);
      EXPECT_TRUE(std::isnan(values->get().at(1)));
    }
  }
}

TEST(CallRunnerTest, ExactlyNOfPreservesBothKindsOfCallEvidence)
{
  using Context = BacktestMethodContext;
  const auto asset =
   make_asset("ABC", "1,100,100,100,100,1\n2,102,104,101,104,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto signal = as_method(ExactlyNOfNode<Context>{
   1, {LogicalNotNode<Context>{CallMatchesNode{"research"}},
       CallMatchesNode{"buy"}}});
  auto calls = CallValues{};
  calls[1].emplace("buy", CallRow{2, "buy", {{"target", 120}}});
  calls[1].emplace("research", CallRow{3, "research", {{"target", 130}}});
  auto setup = call_setup_with_values(
   std::move(calls), call_rule(ValueMethod{10.0}, {}, {}, signal));
  setup.series_methods.set("buy target", as_method(CallNode{"buy", "target"}));
  setup.series_methods.set("research target",
                           as_method(CallNode{"research", "target"}));
  auto runner = SingleBacktest{asset, market, broker, profile, {setup}, 1'000};
  auto results = std::vector<SeriesEvaluationResults>(1);
  auto timeline = BacktestTimeline{};

  runner.run(results, timeline);
  runner.run(results, timeline);

  ASSERT_TRUE(timeline.open_position(1));
  const auto decisions = timeline.position_sizing_decisions(0);
  ASSERT_EQ(decisions.size(), 1U);
  EXPECT_EQ(decisions.front().call_row, 2U);
  const auto buy = results[0].results(std::string{"buy target"});
  const auto research = results[0].results(std::string{"research target"});
  ASSERT_TRUE(buy);
  ASSERT_TRUE(research);
  EXPECT_DOUBLE_EQ(buy->get().at(1), 120);
  EXPECT_DOUBLE_EQ(research->get().at(1), 130);
}

TEST(CallPortfolioTest, CustomPriceUsesTheCurrentCallAndEarlierRealAssetData)
{
  const auto asset = make_asset("ABC",
                                "1,100,101,99,100,1\n"
                                "3,110,115,103,110,1\n"
                                "4,110,112,109,111,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto setup = call_setup(
   {{1, CallRow{.row = 2, .fields = {{"risk", 7}, {"fill", 105}}}},
    {2, CallRow{.row = 3, .fields = {{"risk", 8}, {"fill", 107}}}},
    {3, CallRow{.row = 4, .fields = {{"risk", 9}, {"fill", 109}}}}},
   call_rule(
    as_method(CallNode{"buy", "risk"}),
    {},
    {},
    as_method(LogicalAndNode<BacktestMethodContext>{
     CallMatchesNode{"buy"},
     GreaterThanNode<BacktestMethodContext>{CloseNode{}, ValueNode{99}}}),
    {as_method(CallNode{"buy", "fill"}), 1}));
  auto runner = PortfolioRunner{
   1'000,
   1,
   1,
   {{{1, 1},
     {1, 1},
     BacktestRunner{asset, market, broker, profile, {setup}, 1'000}}}};
  auto results = PortfolioResults{};

  ASSERT_EQ(runner.run_batch(results, 10), 3U);
  const auto& timeline = results.backtests().front().timeline();
  EXPECT_FALSE(timeline.open_position(0));
  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->entry_price(), 109);
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->risk_distance(), 9);
  ASSERT_EQ(timeline.position_sizing_decisions(1).size(), 1U);
  EXPECT_EQ(timeline.position_sizing_decisions(1).front().call_row, 4U);
}

TEST(CallRunnerTest, StrategyInterpretsTagsAsEntryExitOrNeither)
{
  using Context = BacktestMethodContext;
  const auto asset = make_asset("ABC",
                                "1,100,101,99,100,1\n"
                                "2,105,106,104,105,1\n"
                                "3,110,117,109,115,1\n"
                                "4,120,121,119,120,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto current_action = CallNode{"sell",
                                       "action",
                                       CallNode::Representation::Decimal,
                                       CallNode::Source::CurrentCandle};
  const auto entry = as_method(
   AllOfNode<Context>{CallMatchesNode{"buy"}, CallMatchesNode{"research"}});
  const auto exit = as_method(AllOfNode<Context>{
   CallMatchesNode{"sell"},
   EqualNode<Context>{current_action, ValueNode{2}},
   EqualNode<Context>{CallNode{"buy", "action"}, ValueNode{1}},
   EqualNode<Context>{CallNode{"research", "score"}, ValueNode{0}}});

  const auto cases = std::vector<std::pair<SignalOrder, double>>{
   {{CloseMethod{}, 0}, 115.0}, {{OpenMethod{}, 1}, 110.0}};
  for(const auto& [order, expected_exit] : cases) {
    const auto rule = BacktestRunner::PositionRule{entry,
                                                   {{true, exit, order}},
                                                   BooleanMethod<false>{},
                                                   0,
                                                   0,
                                                   ValueMethod{10.0},
                                                   {},
                                                   {OpenMethod{}, 1}};
    auto calls = CallValues{};
    calls[1].emplace("buy", CallRow{1, "buy", {{"action", 1}}});
    calls[1].emplace("research", CallRow{2, "research", {{"score", 0}}});
    calls[2].emplace("research", CallRow{3, "research", {{"score", 99}}});
    calls[3].emplace("sell", CallRow{4, "sell", {{"action", 2}}});
    const auto setup = call_setup_with_values(std::move(calls), rule);
    auto runner =
     SingleBacktest{asset, market, broker, profile, {setup}, 1'000};
    auto results = std::vector<SeriesEvaluationResults>(1);
    auto timeline = BacktestTimeline{};

    for(std::size_t i = 0; i < asset.size(); ++i)
      runner.run(results, timeline);

    ASSERT_TRUE(timeline.open_position(0));
    ASSERT_TRUE(timeline.open_position(1));
    EXPECT_TRUE(timeline.trade_events(1).empty());
    ASSERT_EQ(timeline.closed_trades(2).size(), 1U);
    EXPECT_DOUBLE_EQ(timeline.closed_trades(2).front().exit_price(),
                     expected_exit);
    EXPECT_FALSE(timeline.open_position(2));
  }
}

TEST(CallPortfolioTest, CustomEntryReadsTheAccountAtTheTouch)
{
  using Context = BacktestMethodContext;
  const auto held =
   make_asset("ABC", "1,100,100,100,100,1\n3,100,140,100,130,1\n");
  const auto fresh =
   make_asset("XYZ", "1,100,100,100,100,1\n3,100,120,90,112,1\n");
  const auto market = Market{"Market"};
  const auto broker = Broker{"Broker"};
  const auto profile = fixed_quantity_profile();
  const auto first = call_setup({{1, CallRow{.row = 2}}}, call_rule());
  const auto touch_signal = as_method(AllOfNode<Context>{
   CallMatchesNode{"buy"},
   GreaterThanNode<Context>{CloseNode{}, ValueNode{99}},
   GreaterThanNode<Context>{EquityNode{}, ValueNode{1'015}}});
  const auto second = call_setup(
   {{3, CallRow{.row = 3}}},
   call_rule(ValueMethod{10.0}, {}, {}, touch_signal, {ValueMethod{110}, 1}));
  auto runner = PortfolioRunner{
   1'000,
   2,
   2,
   {{{1, 1},
     {1, 1},
     BacktestRunner{held, market, broker, profile, {first}, 1'000}},
    {{1, 1},
     {2, 1},
     BacktestRunner{fresh, market, broker, profile, {second}, 1'000}}},
   {},
   IntrabarPath::HighFirst};
  auto results = PortfolioResults{};

  ASSERT_EQ(runner.run_batch(results, 10), 2U);
  const auto& timeline = results.backtests()[1].timeline();
  EXPECT_FALSE(timeline.open_position(0));
  ASSERT_TRUE(timeline.open_position(1));
  EXPECT_DOUBLE_EQ(timeline.open_position(1)->entry_price(), 110);
}
