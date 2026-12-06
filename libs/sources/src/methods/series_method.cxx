module;

#include <string>
#include <utility>

export module pludux:methods.series_method;

export namespace pludux {

class SeriesMethod {
public:
  SeriesMethod(std::string name)
  : name_{std::move(name)}
  {
  }

  auto operator==(this const SeriesMethod& self,
                  const SeriesMethod& other) noexcept -> bool
  {
    return self.name_ == other.name_;
  }

  auto operator!=(this const SeriesMethod& self,
                  const SeriesMethod& other) noexcept -> bool
  {
    return !(self == other);
  }

  auto name(this const SeriesMethod& self) noexcept -> const std::string&
  {
    return self.name_;
  }

  void name(this SeriesMethod& self, std::string new_name) noexcept
  {
    self.name_ = std::move(new_name);
  }

private:
  std::string name_{};
};

} // namespace pludux
