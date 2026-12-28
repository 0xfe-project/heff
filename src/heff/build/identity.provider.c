#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <stdio.h>
#include <string.h>

#ifndef HEFF_COMPILER_IDENTITY
static FILE *heff_identity_executable(void) {
  char path[4096];
#if defined(_WIN32)
  DWORD n = GetModuleFileNameA(NULL, path, sizeof path);
  if (n == 0 || n >= sizeof path) return NULL;
#elif defined(__APPLE__)
  uint32_t n = sizeof path;
  if (_NSGetExecutablePath(path, &n) != 0) return NULL;
#else
  ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
  if (n < 0) return NULL;
  path[n] = 0;
#endif
  return fopen(path, "rb");
}

static uint64_t heff_identity_mix(uint64_t h, uint64_t word, uint64_t by) {
  h = (h ^ word) * by;
  return h ^ (h >> 32);
}

static V heff_identity(void) {
  static uint64_t words[1 << 13];
  static char text[33];
  if (text[0]) return heff_str_text(text);
  FILE *f = heff_identity_executable();
  if (!f) return heff_str_text("");
  uint64_t a = 0x9e3779b97f4a7c15u, b = 0xc2b2ae3d27d4eb4fu, size = 0;
  size_t n;
  while ((n = fread(words, 1, sizeof words, f)) > 0) {
    memset((char *)words + n, 0, sizeof words - n);
    size += n;
    for (size_t i = 0; i < (n + 7) / 8; i++) {
      a = heff_identity_mix(a, words[i], 0xff51afd7ed558ccdu);
      b = heff_identity_mix(b, words[i], 0xc4ceb9fe1a85ec53u);
    }
  }
  int failed = ferror(f);
  fclose(f);
  if (failed) return heff_str_text("");
  a = heff_identity_mix(a, size, 0xff51afd7ed558ccdu);
  b = heff_identity_mix(b, size, 0xc4ceb9fe1a85ec53u);
  snprintf(text, sizeof text, "%016llx%016llx", (unsigned long long)a, (unsigned long long)b);
  return heff_str_text(text);
}
#else
static V heff_identity(void) { return heff_str_text(HEFF_COMPILER_IDENTITY); }
#endif

static V heff_provider_identity(V p, V k) {
  switch (heff_tag_of(p)) {
  case TAG_CompilerIdentity: {
    V f = heff_dup(heff_field(p, 0));
    heff_drop(p);
    V x = heff_answer(f, heff_identity());
    return heff_tail(k, 1, &x);
  }
  default:
    heff_fail("not an operation of identity");
    return 0;
  }
}
