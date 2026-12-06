module;

#include <cstdint>
#include <utility>
#include <vector>

export module pludux:nodes.at_least_n_of_node;

import :methods.at_least_n_of_method;
import :node_to_erased_method;
import :nodes.erased_node;

export namespace pludux {

template<typename TContext>
class AtLeastNOfNode final {
public:
  AtLeastNOfNode() = default;

  AtLeastNOfNode(std::uint32_t minimum,
                 std::vector<ErasedNode<TContext>> conditions)
  : minimum_{minimum}
  , conditions_{std::move(conditions)}
  {
  }

  auto operator==(const AtLeastNOfNode&) const noexcept -> bool = default;

  auto minimum(this const AtLeastNOfNode& self) noexcept -> std::uint32_t
  {
    return self.minimum_;
  }

  void minimum(this AtLeastNOfNode& self, std::uint32_t minimum) noexcept
  {
    self.minimum_ = minimum;
  }

  auto conditions(this const AtLeastNOfNode& self) noexcept
   -> const std::vector<ErasedNode<TContext>>&
  {
    return self.conditions_;
  }

  void conditions(this AtLeastNOfNode& self,
                  std::vector<ErasedNode<TContext>> conditions) noexcept
  {
    self.conditions_ = std::move(conditions);
  }

private:
  std::uint32_t minimum_{1};
  std::vector<ErasedNode<TContext>> conditions_;
};

template<typename TContext>
auto pludux_tag_invoke(NodeToErasedMethod<TContext>,
                       const AtLeastNOfNode<TContext>& node,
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
   AtLeastNOfMethod<ErasedSeriesMethod<TContext>>{node.minimum(),
                                                  std::move(conditions)}};
}

} // namespace pludux
