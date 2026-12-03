module;

#include <initializer_list>
#include <utility>
#include <vector>

export module pludux:nodes.none_of_node;

import :methods.none_of_method;
import :node_to_erased_method;
import :nodes.erased_node;

export namespace pludux {

template<typename TContext>
class NoneOfNode final {
public:
  NoneOfNode() = default;

  NoneOfNode(std::initializer_list<ErasedNode<TContext>> conditions)
  : conditions_{conditions}
  {
  }

  explicit NoneOfNode(std::vector<ErasedNode<TContext>> conditions)
  : conditions_{std::move(conditions)}
  {
  }

  auto operator==(const NoneOfNode& other) const noexcept -> bool = default;

  auto conditions(this const NoneOfNode& self) noexcept
   -> const std::vector<ErasedNode<TContext>>&
  {
    return self.conditions_;
  }

  void conditions(this NoneOfNode& self,
                  std::vector<ErasedNode<TContext>> conditions) noexcept
  {
    self.conditions_ = std::move(conditions);
  }

private:
  std::vector<ErasedNode<TContext>> conditions_;
};

template<typename TContext>
auto pludux_tag_invoke(NodeToErasedMethod<TContext>,
                       const NoneOfNode<TContext>& node,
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
   NoneOfMethod<ErasedSeriesMethod<TContext>>{std::move(conditions)}};
}

} // namespace pludux
