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

  auto count() const noexcept -> std::uint32_t
  {
    return count_;
  }

  auto conditions() const noexcept -> const std::vector<TMethod>&
  {
    return conditions_;
  }

private:
  std::uint32_t count_;
  std::vector<TMethod> conditions_;
};

} // namespace pludux
