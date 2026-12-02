// Minimal host test helpers for the Cezanne firmware headers.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>

static int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { g_failures++; std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ_STR(a, b) do { std::string _a = (a), _b = (b); if (_a != _b) { g_failures++; \
  std::printf("%s:%d: CHECK_EQ_STR failed: %s\n  got:      %s\n  expected: %s\n", __FILE__, __LINE__, #a, _a.c_str(), _b.c_str()); } } while (0)
#define TEST(name) static void name()
#define RUN(name) do { name(); } while (0)
#define REPORT(file) (std::printf("%s: %d failures\n", file, g_failures), g_failures ? 1 : 0)
