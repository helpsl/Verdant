// A non-owning reference to a callable: two words, no allocation. The callable must outlive
// it, so bind named lambdas only (a temporary doesn't bind).
#pragma once

#include <type_traits>
#include <utility>

namespace verdant {

template <typename Sig>
class FnRef;

template <typename R, typename... A>
class FnRef<R(A...)> {
public:
  FnRef() = default;
  template <typename F>
    requires(!std::is_same_v<std::remove_cv_t<F>, FnRef>)
  FnRef(F& f)                                                      // NOLINT: implicit from any callable lvalue
      : callable(const_cast<void*>(static_cast<const void*>(&f))), // NOLINT(cppcoreguidelines-pro-type-const-cast): erased; invoke restores F, const or not
        invoke([](void* target, A... args) -> R { return (*static_cast<F*>(target))(std::forward<A>(args)...); }) {}
  explicit operator bool() const { return invoke != nullptr; }
  R operator()(A... args) const { return invoke(callable, std::forward<A>(args)...); }

private:
  void* callable = nullptr;
  R(*invoke)
  (void*, A...) = nullptr;
};

} // namespace verdant
