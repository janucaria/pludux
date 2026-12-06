module;

#include <cstdint>
#include <utility>
#include <vector>

export module pludux:nodes.exactly_n_of_node;

import :methods.exactly_n_of_method;
import :node_to_erased_method;
import :nodes.erased_node;

export namespace pludux {

template<typename TContext>
class ExactlyNOfNode final {
public:
  ExactlyNOfNode() = default;

  ExactlyNOfNode(std::uint32_t count,
                 std::vector<ErasedNode<TContext>> conditions)
  : count_{count}
  , conditions_{std::move(conditions)}
  {
  }

  auto operator==(const ExactlyNOfNode&) const noexcept -> bool = default;

  auto count(this const ExactlyNOfNode& self) noexcept -> std::uint32_t
  {
    return self.count_;
  }

  void count(this ExactlyNOfNode& self, std::uint32_t count) noexcept
  {
    self.count_ = count;
  }

  auto conditions(this const ExactlyNOfNode& self) noexcept
   -> const std::vector<ErasedNode<TContext>>&
  {
    return self.conditions_;
  }

  void conditions(this ExactlyNOfNode& self,
                  std::vector<ErasedNode<TContext>> conditions) noexcept
  {
    self.conditions_ = std::move(conditions);
  }

private:
  std::uint32_t count_{1};
  std::vector<ErasedNode<TContext>> conditions_;
};

template<typename TContext>
auto pludux_tag_invoke(NodeToErasedMethod<TContext>,
                       const ExactlyNOfNode<TContext>& node,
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
   ExactlyNOfMethod<ErasedSeriesMethod<TContext>>{node.count(),
                                                  std::move(conditions)}};
}

} // namespace pludux
