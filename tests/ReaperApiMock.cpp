#include "ReaperApiMock.h"

namespace {

ReaperApiMock* g_installed = nullptr;

ReaperApiMock& Installed() { return *g_installed; }

// Forwards a C function pointer call to the mock method MockMethod on the
// installed ReaperApiMock. Sig is the function type, e.g. int(ReaProject*).
template <typename Sig>
struct Forwarder;

template <typename R, typename... A>
struct Forwarder<R(A...)> {
  template <R (ReaperApiMock::*MockMethod)(A...)>
  static R Call(A... args) {
    return (Installed().*MockMethod)(args...);
  }
};

}  // namespace

// Qualified because the mock methods share names with the REAPER function
// pointers
#define REAPER_API_MOCK_BIND(ret, name, args) \
  ::name = &Forwarder<ret args>::template Call<&ReaperApiMock::name>;
#define REAPER_API_MOCK_UNBIND(ret, name, args) ::name = nullptr;

void ReaperApiMock::Install(ReaperApiMock& mock) {
  g_installed = &mock;
  REAPER_API_MOCK_FUNCTIONS(REAPER_API_MOCK_BIND)
}

void ReaperApiMock::Uninstall() {
  g_installed = nullptr;
  REAPER_API_MOCK_FUNCTIONS(REAPER_API_MOCK_UNBIND)
}
