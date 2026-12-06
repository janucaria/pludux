module;

#include <cstdint>
#include <utility>
#include <vector>

export module pludux:methods.at_least_n_of_method;

export namespace pludux {

template<typename TMethod>
class AtLeastNOfMethod {
public:
  AtLeastNOfMethod(std::uint32_t minimum, std::vector<TMethod> conditions)
  : minimum_{minimum}
  , conditions_{std::move(conditions)}
  {
  }

  auto operator==(const AtLeastNOfMethod&) const noexcept -> bool = default;

  auto minimum(this const AtLeastNOfMethod& self) noexcept -> std::uint32_t
  {
    return self.minimum_;
  }

  auto conditions(this const AtLeastNOfMethod& self) noexcept
   -> const std::vector<TMethod>&
  {
    return self.conditions_;
  }

private:
  std::uint32_t minimum_;
  std::vector<TMethod> conditions_;
};

} // namespace pludux
