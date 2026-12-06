module;

#include <utility>
#include <vector>

export module pludux:nodes.one_of_node;

import :node_to_erased_method;
import :nodes.erased_node;
import :nodes.exactly_n_of_node;

export namespace pludux {

template<typename TContext>
class OneOfNode final {
public:
  OneOfNode() = default;

  explicit OneOfNode(std::vector<ErasedNode<TContext>> conditions)
  : exactly_one_{1, std::move(conditions)}
  {
  }

  auto operator==(const OneOfNode&) const noexcept -> bool = default;

  auto conditions(this const OneOfNode& self) noexcept
   -> const std::vector<ErasedNode<TContext>>&
  {
    return self.exactly_one_.conditions();
  }

  void conditions(this OneOfNode& self,
                  std::vector<ErasedNode<TContext>> conditions) noexcept
  {
    self.exactly_one_.conditions(std::move(conditions));
  }

  friend auto pludux_tag_invoke(NodeToErasedMethod<TContext> tag,
                                const OneOfNode& node,
                                NodeToErasedMethodContext& context)
   -> ErasedSeriesMethod<TContext>
  {
    return pludux_tag_invoke(tag, node.exactly_one_, context);
  }

private:
  ExactlyNOfNode<TContext> exactly_one_;
};

} // namespace pludux
