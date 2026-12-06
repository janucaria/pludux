#include <gtest/gtest.h>

#include <cstddef>
#include <concepts>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

import pludux;

using namespace pludux;

namespace {

struct ConcreteMethodContext {
  auto call_series_method(this const ConcreteMethodContext&,
                          const std::string&,
                          AssetSnapshot) -> double
  {
    return 0.0;
  }

  auto call_series_method(this const ConcreteMethodContext&,
                          const std::string&,
                          AssetSnapshot,
                          MethodOutput) -> double
  {
    return 0.0;
  }

  auto get_series_result(this const ConcreteMethodContext&,
                         const std::string&,
                         std::size_t) -> double
  {
    return 0.0;
  }

  template<typename TMethodKey>
  auto get_series_results(this ConcreteMethodContext& self, TMethodKey)
   -> std::vector<double>&
  {
    return self.results;
  }

  auto index(this const ConcreteMethodContext&) -> std::size_t
  {
    return 0;
  }

  std::vector<double> results;
};

} // namespace

TEST(TypedCompositeNodeTest, LookbackConvertsAndEvaluatesForConcreteContext)
{
  const auto node = LookbackNode<ConcreteMethodContext>{
   ErasedNode<ConcreteMethodContext>{CloseNode{}}, 1};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto method =
   node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
  const auto history = AssetHistory{{"Close", {4.0, 3.0}}};
  const auto snapshot = AssetSnapshot{history};

  EXPECT_DOUBLE_EQ(
   evaluate_series_method(method, snapshot[0], ConcreteMethodContext{}), 4.0);
}

TEST(TypedCompositeNodeTest, OperatorsComposeTypedChildrenAndEvaluate)
{
  const auto node = BinaryOperatorNode<std::plus<>, ConcreteMethodContext>{
   ErasedNode<ConcreteMethodContext>{ValueNode{2.0}},
   ErasedNode<ConcreteMethodContext>{
    UnaryOperatorNode<std::negate<>, ConcreteMethodContext>{
     ErasedNode<ConcreteMethodContext>{LookbackNode<ConcreteMethodContext>{
      ErasedNode<ConcreteMethodContext>{CloseNode{}}, 1}}}}};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto method =
   node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
  const auto history = AssetHistory{{"Close", {5.0, 3.0}}};
  const auto snapshot = AssetSnapshot{history};

  EXPECT_DOUBLE_EQ(
   evaluate_series_method(method, snapshot[0], ConcreteMethodContext{}), -3.0);
}

TEST(TypedCompositeNodeTest, AllOfComposesAndEvaluatesForConcreteContext)
{
  const auto node = AllOfNode<ConcreteMethodContext>{{
   ErasedNode<ConcreteMethodContext>{TrueNode{}},
   ErasedNode<ConcreteMethodContext>{TrueNode{}}}};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto method =
   node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
  const auto snapshot = AssetSnapshot{AssetHistory{{"Close", {5.0}}}};

  EXPECT_DOUBLE_EQ(
   evaluate_series_method(method, snapshot[0], ConcreteMethodContext{}), 1.0);
}

TEST(TypedCompositeNodeTest, AnyOfComposesAndEvaluatesForConcreteContext)
{
  const auto node = AnyOfNode<ConcreteMethodContext>{{
   ErasedNode<ConcreteMethodContext>{FalseNode{}},
   ErasedNode<ConcreteMethodContext>{TrueNode{}}}};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto method =
   node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
  const auto snapshot = AssetSnapshot{AssetHistory{{"Close", {5.0}}}};

  EXPECT_DOUBLE_EQ(
   evaluate_series_method(method, snapshot[0], ConcreteMethodContext{}), 1.0);
}

TEST(TypedCompositeNodeTest, NoneOfIsTrueWhenNoChildIsTrue)
{
  using Node = NoneOfNode<ConcreteMethodContext>;
  const auto history = AssetHistory{{"Close", {5.0}}};
  const auto snapshot = AssetSnapshot{history};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto evaluate = [&](const Node& node) {
    const auto method =
     node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
    return evaluate_series_method(method, snapshot[0], ConcreteMethodContext{});
  };

  EXPECT_DOUBLE_EQ(evaluate(Node{}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{FalseNode{}, FalseNode{}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{FalseNode{}, TrueNode{}}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{TrueNode{}, TrueNode{}}), 0.0);
}

TEST(TypedCompositeNodeTest, AtLeastNOfCountsPassingConditions)
{
  using Node = AtLeastNOfNode<ConcreteMethodContext>;
  const auto history = AssetHistory{{"Close", {5.0}}};
  const auto snapshot = AssetSnapshot{history};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto evaluate = [&](const Node& node) {
    const auto method =
     node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
    return evaluate_series_method(method, snapshot[0], ConcreteMethodContext{});
  };

  EXPECT_DOUBLE_EQ(evaluate(Node{}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{0, {}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, FalseNode{}}}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, FalseNode{}, TrueNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, TrueNode{}, TrueNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{3, {TrueNode{}, TrueNode{}}}), 0.0);
}

TEST(TypedCompositeNodeTest, AtMostNOfCapsPassingConditions)
{
  using Node = AtMostNOfNode<ConcreteMethodContext>;
  const auto history = AssetHistory{{"Close", {5.0}}};
  const auto snapshot = AssetSnapshot{history};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto evaluate = [&](const Node& node) {
    const auto method =
     node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
    return evaluate_series_method(method, snapshot[0], ConcreteMethodContext{});
  };

  EXPECT_DOUBLE_EQ(evaluate(Node{}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{0, {FalseNode{}, FalseNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{0, {FalseNode{}, TrueNode{}}}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, FalseNode{}, FalseNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, FalseNode{}, TrueNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, TrueNode{}, TrueNode{}}}), 0.0);
  EXPECT_DOUBLE_EQ(
   evaluate(Node{std::numeric_limits<std::uint32_t>::max(), {TrueNode{}}}),
   1.0);
}

TEST(TypedCompositeNodeTest, ExactlyNOfRequiresTheExactCount)
{
  using Node = ExactlyNOfNode<ConcreteMethodContext>;
  const auto history = AssetHistory{{"Close", {5.0}}};
  const auto snapshot = AssetSnapshot{history};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto evaluate = [&](const Node& node) {
    const auto method =
     node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
    return evaluate_series_method(method, snapshot[0], ConcreteMethodContext{});
  };

  EXPECT_DOUBLE_EQ(evaluate(Node{}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{0, {}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{0, {FalseNode{}, FalseNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{0, {FalseNode{}, TrueNode{}}}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, FalseNode{}, FalseNode{}}}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, FalseNode{}, TrueNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, TrueNode{}, TrueNode{}}}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{2, {TrueNode{}, TrueNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{3, {TrueNode{}, TrueNode{}}}), 0.0);
}

TEST(TypedCompositeNodeTest, OneOfRequiresOnePassingCondition)
{
  using Node = OneOfNode<ConcreteMethodContext>;
  const auto history = AssetHistory{{"Close", {5.0}}};
  const auto snapshot = AssetSnapshot{history};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto evaluate = [&](const Node& node) {
    const auto method =
     node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
    return evaluate_series_method(method, snapshot[0], ConcreteMethodContext{});
  };

  EXPECT_DOUBLE_EQ(evaluate(Node{}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{{FalseNode{}, FalseNode{}}}), 0.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{{FalseNode{}, TrueNode{}, FalseNode{}}}), 1.0);
  EXPECT_DOUBLE_EQ(evaluate(Node{{TrueNode{}, TrueNode{}, FalseNode{}}}), 0.0);
}

TEST(TypedCompositeNodeTest, MacdConvertsTypedMultiInputChildren)
{
  const auto node = MacdNode<ConcreteMethodContext>{
   ErasedNode<ConcreteMethodContext>{CloseNode{}},
   ErasedNode<ConcreteMethodContext>{ValueNode{5.0}},
    ErasedNode<ConcreteMethodContext>{ValueNode{10.0}},
    ErasedNode<ConcreteMethodContext>{ValueNode{3.0}}};
  static_assert(std::same_as<decltype(node.source()),
                             const ErasedNode<ConcreteMethodContext>&>);
  static_assert(std::same_as<decltype(node.fast_period()),
                             const ErasedNode<ConcreteMethodContext>&>);
  static_assert(std::same_as<decltype(node.slow_period()),
                             const ErasedNode<ConcreteMethodContext>&>);
  static_assert(std::same_as<decltype(node.signal_period()),
                             const ErasedNode<ConcreteMethodContext>&>);
  auto conversion_context = NodeToErasedMethodContext{};
  const auto method =
   node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
  static_assert(std::same_as<std::remove_cvref_t<decltype(method)>,
                             ErasedSeriesMethod<ConcreteMethodContext>>);
}

TEST(TypedCompositeNodeTest, StochRsiConvertsTypedMultiInputChildren)
{
  const auto node = StochRsiNode<ConcreteMethodContext>{
   ErasedNode<ConcreteMethodContext>{CloseNode{}},
   ErasedNode<ConcreteMethodContext>{ValueNode{3.0}},
   ErasedNode<ConcreteMethodContext>{ValueNode{3.0}},
   ErasedNode<ConcreteMethodContext>{ValueNode{2.0}},
   ErasedNode<ConcreteMethodContext>{ValueNode{2.0}}};
  auto conversion_context = NodeToErasedMethodContext{};
  const auto method =
   node_to_erased_method<ConcreteMethodContext>(node, conversion_context);
  static_assert(std::same_as<std::remove_cvref_t<decltype(method)>,
                             ErasedSeriesMethod<ConcreteMethodContext>>);
}
