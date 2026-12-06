module;

#include <cstdint>
#include <utility>
#include <vector>

export module pludux:methods.at_most_n_of_method;

export namespace pludux {

template<typename TMethod>
class AtMostNOfMethod {
public:
  AtMostNOfMethod(std::uint32_t maximum, std::vector<TMethod> conditions)
  : maximum_{maximum}
  , conditions_{std::move(conditions)}
  {
  }

  auto operator==(const AtMostNOfMethod&) const noexcept -> bool = default;

  auto maximum(this const AtMostNOfMethod& self) noexcept -> std::uint32_t
  {
    return self.maximum_;
  }

  auto conditions(this const AtMostNOfMethod& self) noexcept
   -> const std::vector<TMethod>&
  {
    return self.conditions_;
  }

private:
  std::uint32_t maximum_;
  std::vector<TMethod> conditions_;
};

} // namespace pludux
