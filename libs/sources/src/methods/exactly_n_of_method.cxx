module;

#include <cstdint>
#include <utility>
#include <vector>

export module pludux:methods.exactly_n_of_method;

export namespace pludux {

template<typename TMethod>
class ExactlyNOfMethod {
public:
  ExactlyNOfMethod(std::uint32_t count, std::vector<TMethod> conditions)
  : count_{count}
  , conditions_{std::move(conditions)}
  {
  }

  auto operator==(const ExactlyNOfMethod&) const noexcept -> bool = default;

  auto count(this const ExactlyNOfMethod& self) noexcept -> std::uint32_t
  {
    return self.count_;
  }

  auto conditions(this const ExactlyNOfMethod& self) noexcept
   -> const std::vector<TMethod>&
  {
    return self.conditions_;
  }

private:
  std::uint32_t count_;
  std::vector<TMethod> conditions_;
};

} // namespace pludux
