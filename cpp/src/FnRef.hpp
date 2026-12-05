// FnRef<R(A...)>: a non-owning reference to a callable (a lambda, a functor), for the
// closures the JavaScript passes around (heightOf, lightAt, hooks). Two words, no
// allocation. It refers to the callable, so the callable must outlive it: bind named
// lambdas only (a temporary doesn't bind).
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
  template <typename F, typename = std::enable_if_t<!std::is_same_v<std::remove_cv_t<F>, FnRef>>>
  FnRef(F& f) // NOLINT: implicit from any callable lvalue
      : callable(const_cast<void*>(static_cast<const void*>(&f))),
        invoke([](void* o, A... a) -> R { return (*static_cast<F*>(o))(std::forward<A>(a)...); }) {}
  explicit operator bool() const { return invoke != nullptr; }
  R operator()(A... a) const { return invoke(callable, std::forward<A>(a)...); }

private:
  void* callable = nullptr;
  R(*invoke)
  (void*, A...) = nullptr;
};

} // namespace verdant
