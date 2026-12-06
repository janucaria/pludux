module;

#include <functional>
#include <utility>

export module pludux:methods.comparison_method;

export namespace pludux {

template<typename TComparator,
         typename TTargetMethod,
         typename TThresholdMethod>
class ComparisonMethod {
public:
  ComparisonMethod(TTargetMethod target, TThresholdMethod threshold)
  : target_{std::move(target)}
  , threshold_{std::move(threshold)}
  {
  }

  auto operator==(const ComparisonMethod& other) const noexcept
   -> bool = default;

  auto target(this const ComparisonMethod& self) noexcept
   -> const TTargetMethod&
  {
    return self.target_;
  }

  void target(this ComparisonMethod& self, TTargetMethod target) noexcept
  {
    self.target_ = std::move(target);
  }

  auto threshold(this const ComparisonMethod& self) noexcept
   -> const TThresholdMethod&
  {
    return self.threshold_;
  }

  void threshold(this ComparisonMethod& self,
                 TThresholdMethod threshold) noexcept
  {
    self.threshold_ = std::move(threshold);
  }

private:
  TTargetMethod target_;
  TThresholdMethod threshold_;
};

template<typename TTargetMethod, typename TThresholdMethod>
using GreaterEqualMethod =
 ComparisonMethod<std::greater_equal<>, TTargetMethod, TThresholdMethod>;

template<typename TTargetMethod, typename TThresholdMethod>
using GreaterThanMethod =
 ComparisonMethod<std::greater<>, TTargetMethod, TThresholdMethod>;

template<typename TTargetMethod, typename TThresholdMethod>
using LessThanMethod =
 ComparisonMethod<std::less<>, TTargetMethod, TThresholdMethod>;

template<typename TTargetMethod, typename TThresholdMethod>
using LessEqualMethod =
 ComparisonMethod<std::less_equal<>, TTargetMethod, TThresholdMethod>;

template<typename TTargetMethod, typename TThresholdMethod>
using EqualMethod =
 ComparisonMethod<std::equal_to<>, TTargetMethod, TThresholdMethod>;

template<typename TTargetMethod, typename TThresholdMethod>
using NotEqualMethod =
 ComparisonMethod<std::not_equal_to<>, TTargetMethod, TThresholdMethod>;

enum class ComparisonDirection { Above, Below };

template<typename TMethod>
class OffsetComparisonMethod {
public:
  OffsetComparisonMethod(
   TMethod target,
   TMethod reference,
   TMethod amount,
   bool by_percent,
   ComparisonDirection direction = ComparisonDirection::Above)
  : target_{std::move(target)}
  , reference_{std::move(reference)}
  , amount_{std::move(amount)}
  , by_percent_{by_percent}
  , direction_{direction}
  {
  }

  auto operator==(const OffsetComparisonMethod&) const -> bool = default;

  auto target(this const OffsetComparisonMethod& self) noexcept
   -> const TMethod&
  {
    return self.target_;
  }
  auto reference(this const OffsetComparisonMethod& self) noexcept
   -> const TMethod&
  {
    return self.reference_;
  }
  auto amount(this const OffsetComparisonMethod& self) noexcept
   -> const TMethod&
  {
    return self.amount_;
  }
  auto by_percent(this const OffsetComparisonMethod& self) noexcept -> bool
  {
    return self.by_percent_;
  }
  auto direction(this const OffsetComparisonMethod& self) noexcept
   -> ComparisonDirection
  {
    return self.direction_;
  }

private:
  TMethod target_;
  TMethod reference_;
  TMethod amount_;
  bool by_percent_;
  ComparisonDirection direction_;
};

} // namespace pludux
