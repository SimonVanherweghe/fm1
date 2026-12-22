// SPDX-License-Identifier: GPL-3.0-only
// The C++ runtime ESPHome needs on the FM-1: new and delete, the standard library's errors (no exceptions: they stop
// the FM-1 with the reason on the crash screen), and the constructors of what is static.
#include <cstdlib>
#include <new>
#include <string>
#include "esph.h"

static void *must(void *p) {
  if (p == nullptr)
    fm1p_die("OUT OF MEMORY");
  return p;
}
void *operator new(size_t n) { return must(malloc(n)); }
void *operator new[](size_t n) { return must(malloc(n)); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return malloc(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return malloc(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }
const std::nothrow_t std::nothrow{};

extern "C" void __cxa_pure_virtual() {
  fm1p_die("PURE VIRTUAL");
  abort();
}
namespace std {
#define DIES(what) \
  { \
    fm1p_die(what); \
    abort(); \
  }
void __throw_bad_alloc() DIES("OUT OF MEMORY")
void __throw_bad_array_new_length() DIES("BAD LENGTH")
void __throw_length_error(const char *) DIES("LENGTH ERROR")
void __throw_logic_error(const char *) DIES("LOGIC ERROR")
void __throw_out_of_range_fmt(const char *, ...) DIES("OUT OF RANGE")
void __throw_bad_function_call() DIES("BAD FUNCTION")
}  // namespace std

// libstdc++ keeps this one in its library, for C++20 too
template void std::string::_M_replace_cold(char *, size_type, const char *, const size_type, const size_type);
