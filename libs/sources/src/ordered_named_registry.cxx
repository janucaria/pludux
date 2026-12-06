module;

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <expected>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

export module pludux:ordered_named_registry;

export namespace pludux {

template<typename TValue>
class OrderedNamedRegistry {
public:
  class Iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = std::pair<const std::string, TValue>;
    using difference_type = std::ptrdiff_t;
    using pointer = value_type*;
    using reference = value_type&;

    Iterator(std::vector<std::string>& ordered_names,
             std::unordered_map<std::string, TValue>& values)
    : ordered_names_{ordered_names}
    , values_{values}
    , index_{0}
    {
    }

    auto operator*(this const Iterator& self) -> reference
    {
      assert(self.index_ < self.ordered_names_.size());
      const auto& name = self.ordered_names_[self.index_];
      if(!self.values_.contains(name)) {
        assert(false);
      }
      return *self.values_.find(name);
    }

    auto operator++(this Iterator& self) -> Iterator&
    {
      ++self.index_;
      return self;
    }

    auto operator++(this Iterator& self, int) -> Iterator
    {
      auto temp = self;
      ++self;
      return temp;
    }

    auto operator++(this Iterator&& self) -> Iterator&
    {
      return ++self;
    }

    auto operator++(this Iterator&& self, int) -> Iterator
    {
      return self++;
    }

    auto operator==(this const Iterator& self, std::default_sentinel_t) noexcept
     -> bool
    {
      return self.index_ >= self.ordered_names_.size();
    }

    auto operator!=(this const Iterator& self, std::default_sentinel_t) noexcept
     -> bool
    {
      return !(self == std::default_sentinel);
    }

  private:
    std::vector<std::string>& ordered_names_;
    std::unordered_map<std::string, TValue>& values_;
    std::size_t index_;
  };

  class ConstIterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = const std::pair<const std::string, TValue>;
    using difference_type = std::ptrdiff_t;
    using pointer = value_type*;
    using reference = value_type&;

    ConstIterator(const std::vector<std::string>& ordered_names,
                  const std::unordered_map<std::string, TValue>& values)
    : ordered_names_{ordered_names}
    , values_{values}
    , index_{0}
    {
    }

    auto operator*(this const ConstIterator& self) -> reference
    {
      assert(self.index_ < self.ordered_names_.size());
      const auto& name = self.ordered_names_[self.index_];
      assert(self.values_.contains(name));
      return *self.values_.find(name);
    }

    auto operator++(this ConstIterator& self) -> ConstIterator&
    {
      ++self.index_;
      return self;
    }

    auto operator++(this ConstIterator& self, int) -> ConstIterator
    {
      auto temp = self;
      ++self;
      return temp;
    }

    auto operator++(this ConstIterator&& self) -> ConstIterator&
    {
      return ++self;
    }

    auto operator++(this ConstIterator&& self, int) -> ConstIterator
    {
      return self++;
    }

    auto operator==(this const ConstIterator& self,
                    std::default_sentinel_t) noexcept -> bool
    {
      return self.index_ >= self.ordered_names_.size();
    }

    auto operator!=(this const ConstIterator& self,
                    std::default_sentinel_t) noexcept -> bool
    {
      return !(self == std::default_sentinel);
    }

  private:
    const std::vector<std::string>& ordered_names_;
    const std::unordered_map<std::string, TValue>& values_;
    std::size_t index_;
  };

  OrderedNamedRegistry() = default;

  OrderedNamedRegistry(std::vector<std::string> ordered_names,
                       std::unordered_map<std::string, TValue> values)
  : ordered_names_{std::move(ordered_names)}
  , values_{std::move(values)}
  {
    assert(ordered_names_.size() == values_.size());
    for(const auto& name : ordered_names_) {
      assert(values_.contains(name));
    }
  }

  auto operator==(this const OrderedNamedRegistry& self,
                  const OrderedNamedRegistry& other) -> bool
  {
    if(self.ordered_names_.size() != other.ordered_names_.size()) {
      return false;
    }

    for(std::size_t i = 0; i < self.ordered_names_.size(); ++i) {
      if(self.ordered_names_[i] != other.ordered_names_[i]) {
        return false;
      }
    }

    for(const auto& name : self.ordered_names_) {
      const auto this_it = self.values_.find(name);
      const auto other_it = other.values_.find(name);

      if((this_it == self.values_.end()) != (other_it == other.values_.end())) {
        return false;
      }

      if(this_it != self.values_.end() &&
         !(this_it->second == other_it->second)) {
        return false;
      }
    }

    return true;
  }

  auto ordered_names(this const OrderedNamedRegistry& self) noexcept
   -> const std::vector<std::string>&
  {
    return self.ordered_names_;
  }

  void ordered_names(this OrderedNamedRegistry& self,
                     std::vector<std::string> new_ordered_names) noexcept
  {
    self.ordered_names_ = std::move(new_ordered_names);
  }

  auto values(this const OrderedNamedRegistry& self) noexcept
   -> const std::unordered_map<std::string, TValue>&
  {
    return self.values_;
  }

  void values(this OrderedNamedRegistry& self,
              std::unordered_map<std::string, TValue> new_values) noexcept
  {
    self.values_ = std::move(new_values);
  }

  void set(this OrderedNamedRegistry& self,
           const std::string& name,
           TValue value) noexcept
  {
    if(self.values_.contains(name)) {
      self.values_.at(name) = std::move(value);
    } else {
      self.ordered_names_.emplace_back(name);
      self.values_.emplace(name, std::move(value));
    }
  }

  auto get(this const OrderedNamedRegistry& self, const std::string& name)
   -> std::optional<TValue>
  {
    const auto it = self.values_.find(name);
    if(it == self.values_.end()) {
      return std::nullopt;
    }
    return it->second;
  }

  auto has(this const OrderedNamedRegistry& self, const std::string& name)
   -> bool
  {
    return self.values_.contains(name);
  }

  auto remove(this OrderedNamedRegistry& self, const std::string& name) noexcept
   -> std::optional<TValue>
  {
    const auto it = self.values_.find(name);
    if(it == self.values_.end()) {
      return std::nullopt;
    }

    auto value = it->second;
    self.values_.erase(it);

    std::erase(self.ordered_names_, name);

    return value;
  }

  auto rename(this OrderedNamedRegistry& self,
              const std::string& old_name,
              const std::string& new_name)
   -> std::expected<void, std::system_error>
  {
    if(!self.has(old_name)) {
      return std::unexpected{std::system_error{
       std::make_error_code(std::errc::invalid_argument),
       std::format("Cannot change name of non-existing name '{}'", old_name)}};
    }

    if(old_name != new_name) {
      auto order_it = std::ranges::find(self.ordered_names_, old_name);
      auto node = self.values_.extract(old_name);
      if(node.empty() || order_it == self.ordered_names_.end()) {
        return std::unexpected{std::system_error{
         std::make_error_code(std::errc::identifier_removed),
         std::format("Failed to extract value with name '{}'", old_name)}};
      }

      auto new_it = std::ranges::find(self.ordered_names_, new_name);
      if(self.values_.contains(new_name)) {
        std::erase(self.ordered_names_, new_name);
        self.values_.extract(new_name);

        order_it = std::ranges::find(self.ordered_names_, old_name);
      }

      node.key() = new_name;
      self.values_.insert(std::move(node));
      *order_it = new_name;

      assert(self.values_.size() == self.ordered_names_.size());
    }

    return std::expected<void, std::system_error>{};
  }

  auto begin(this OrderedNamedRegistry& self) noexcept -> Iterator
  {
    return Iterator{self.ordered_names_, self.values_};
  }

  auto begin(this OrderedNamedRegistry&& self) noexcept -> Iterator
  {
    return self.begin();
  }

  auto begin(this const OrderedNamedRegistry& self) noexcept -> ConstIterator
  {
    return ConstIterator{self.ordered_names_, self.values_};
  }

  auto end(this const OrderedNamedRegistry&) noexcept -> std::default_sentinel_t
  {
    return std::default_sentinel;
  }

  auto size(this const OrderedNamedRegistry& self) noexcept -> size_t
  {
    assert(self.values_.size() == self.ordered_names_.size());
    return self.values_.size();
  }

  auto empty(this const OrderedNamedRegistry& self) noexcept -> bool
  {
    assert(self.values_.size() == self.ordered_names_.size());
    return self.values_.empty();
  }

private:
  std::vector<std::string> ordered_names_;
  std::unordered_map<std::string, TValue> values_;
};

} // namespace pludux