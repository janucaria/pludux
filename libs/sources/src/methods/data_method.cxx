module;

#include <string>
#include <utility>

export module pludux:methods.data_method;

export namespace pludux {

class DataMethod {
public:
  DataMethod() = default;

  explicit DataMethod(std::string field)
  : field_{std::move(field)}
  {
  }

  auto operator==(this const DataMethod& self, const DataMethod& other) noexcept
   -> bool
  {
    return self.field_ == other.field_;
  }

  auto operator!=(this const DataMethod& self, const DataMethod& other) noexcept
   -> bool
  {
    return !(self == other);
  }

  auto field(this const DataMethod& self) -> const std::string&
  {
    return self.field_;
  }

  void field(this DataMethod& self, std::string new_field)
  {
    self.field_ = std::move(new_field);
  }

private:
  std::string field_{};
};

} // namespace pludux
