// The server's and the shared network code's tests: TEST(name) { CHECK(...); }.

#pragma once

namespace tests {
struct Registrar {
  Registrar(const char* name, void (*run)());
};
void Check(bool ok, const char* what, const char* file, int line);
}  // namespace tests

#define TEST(name)                                             \
  static void test_##name();                                   \
  static const ::tests::Registrar registrar_##name(#name, test_##name); \
  static void test_##name()
#define CHECK(condition) ::tests::Check(bool(condition), #condition, __FILE__, __LINE__)
