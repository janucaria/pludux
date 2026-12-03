module;

#include <initializer_list>
#include <utility>
#include <vector>

export module pludux:methods.none_of_method;

export namespace pludux {

template<typename TMethod>
class NoneOfMethod {
public:
  NoneOfMethod(std::initializer_list<TMethod> conditions)
  : conditions_{conditions}
  {
  }

  explicit NoneOfMethod(std::vector<TMethod> conditions)
  : conditions_{std::move(conditions)}
  {
  }

  auto operator==(const NoneOfMethod& other) const noexcept -> bool = default;

  auto conditions(this const NoneOfMethod& self) noexcept
   -> const std::vector<TMethod>&
  {
    return self.conditions_;
  }

  void conditions(this NoneOfMethod& self,
                  std::vector<TMethod> conditions) noexcept
  {
    self.conditions_ = std::move(conditions);
  }

private:
  std::vector<TMethod> conditions_;
};

} // namespace pludux