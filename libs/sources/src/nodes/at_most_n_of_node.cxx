module;

#include <cstdint>
#include <utility>
#include <vector>

export module pludux:nodes.at_most_n_of_node;

import :methods.at_most_n_of_method;
import :node_to_erased_method;
import :nodes.erased_node;

export namespace pludux {

template<typename TContext>
class AtMostNOfNode final {
public:
  AtMostNOfNode() = default;

  AtMostNOfNode(std::uint32_t maximum,
                std::vector<ErasedNode<TContext>> conditions)
  : maximum_{maximum}
  , conditions_{std::move(conditions)}
  {
  }

  auto operator==(const AtMostNOfNode&) const noexcept -> bool = default;

  auto maximum() const noexcept -> std::uint32_t
  {
    return maximum_;
  }

  void maximum(std::uint32_t maximum) noexcept
  {
    maximum_ = maximum;
  }

  auto conditions() const noexcept -> const std::vector<ErasedNode<TContext>>&
  {
    return conditions_;
  }

  void conditions(std::vector<ErasedNode<TContext>> conditions) noexcept
  {
    conditions_ = std::move(conditions);
  }

private:
  std::uint32_t maximum_{1};
  std::vector<ErasedNode<TContext>> conditions_;
};

template<typename TContext>
auto pludux_tag_invoke(NodeToErasedMethod<TContext>,
                       const AtMostNOfNode<TContext>& node,
                       NodeToErasedMethodContext& context)
 -> ErasedSeriesMethod<TContext>
{
  auto conditions = std::vector<ErasedSeriesMethod<TContext>>{};
  conditions.reserve(node.conditions().size());
  for(const auto& condition : node.conditions()) {
    conditions.emplace_back(
     node_to_erased_method<TContext>(condition, context));
  }

  return ErasedSeriesMethod<TContext>{
   AtMostNOfMethod<ErasedSeriesMethod<TContext>>{node.maximum(),
                                                 std::move(conditions)}};
}

} // namespace pludux
