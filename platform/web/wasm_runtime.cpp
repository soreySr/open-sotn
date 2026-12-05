// Minimal C/C++ runtime for building the core to WebAssembly with plain
// clang + wasm-ld, no Emscripten or WASI SDK required.
//
// Provides just what requiem_core needs: an allocator, mem*/str* functions,
// a small snprintf, operator new/delete and libstdc++'s throw hooks.
// When the project later builds with Emscripten, this file isn't used.
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <new>
#include <string>

extern "C" {

// ---- memory ---------------------------------------------------------------
// Size-class allocator: blocks are rounded up to a power of two and freed
// blocks go on a per-class free list. Simple, fast, and plenty for the core.

extern unsigned char __heap_base;
static uintptr_t g_heap_top = 0;
static void* g_free_lists[32];

static void* grow(size_t bytes) {
  if (!g_heap_top) g_heap_top = (reinterpret_cast<uintptr_t>(&__heap_base) + 15) & ~uintptr_t(15);
  uintptr_t p = g_heap_top;
  uintptr_t end = p + bytes;
  uintptr_t have = __builtin_wasm_memory_size(0) * 65536u;
  if (end > have) {
    size_t pages = (end - have + 65535) / 65536;
    if (__builtin_wasm_memory_grow(0, pages) == size_t(-1)) return nullptr;
  }
  g_heap_top = end;
  return reinterpret_cast<void*>(p);
}

void* malloc(size_t n) {
  if (n == 0) n = 1;
  int cls = 4;  // 16 bytes minimum
  while ((size_t(1) << cls) < n + 16) ++cls;
  void* block;
  if (g_free_lists[cls]) {
    block = g_free_lists[cls];
    g_free_lists[cls] = *static_cast<void**>(block);
  } else {
    block = grow(size_t(1) << cls);
    if (!block) return nullptr;
  }
  *static_cast<uint32_t*>(block) = uint32_t(cls);  // 16-byte header keeps alignment
  return static_cast<unsigned char*>(block) + 16;
}

void free(void* p) {
  if (!p) return;
  void* block = static_cast<unsigned char*>(p) - 16;
  uint32_t cls = *static_cast<uint32_t*>(block);
  *static_cast<void**>(block) = g_free_lists[cls];
  g_free_lists[cls] = block;
}

void* memcpy(void* dst, const void* src, size_t n) {
  auto* d = static_cast<unsigned char*>(dst);
  auto* s = static_cast<const unsigned char*>(src);
  while (n--) *d++ = *s++;
  return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
  auto* d = static_cast<unsigned char*>(dst);
  auto* s = static_cast<const unsigned char*>(src);
  if (d < s) { while (n--) *d++ = *s++; }
  else { d += n; s += n; while (n--) *--d = *--s; }
  return dst;
}

void* memset(void* dst, int c, size_t n) {
  auto* d = static_cast<unsigned char*>(dst);
  while (n--) *d++ = static_cast<unsigned char>(c);
  return dst;
}

int memcmp(const void* a, const void* b, size_t n) {
  auto* x = static_cast<const unsigned char*>(a);
  auto* y = static_cast<const unsigned char*>(b);
  for (; n; --n, ++x, ++y)
    if (*x != *y) return *x < *y ? -1 : 1;
  return 0;
}

void* memchr(const void* s, int c, size_t n) {
  auto* p = static_cast<const unsigned char*>(s);
  for (; n; --n, ++p)
    if (*p == static_cast<unsigned char>(c)) return const_cast<unsigned char*>(p);
  return nullptr;
}

size_t strlen(const char* s) {
  size_t n = 0;
  while (s[n]) ++n;
  return n;
}

// ---- snprintf: %s %c %d %u %x with optional zero-pad width and l/ll -------

int vsnprintf(char* buf, size_t cap, const char* fmt, va_list ap) {
  size_t n = 0;
  auto out = [&](char c) { if (n + 1 < cap) buf[n] = c; ++n; };
  for (; *fmt; ++fmt) {
    if (*fmt != '%') { out(*fmt); continue; }
    ++fmt;
    bool zero = false;
    int width = 0, longs = 0;
    if (*fmt == '0') { zero = true; ++fmt; }
    while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
    while (*fmt == 'l') { ++longs; ++fmt; }
    char tmp[24];
    int len = 0;
    bool neg = false;
    switch (*fmt) {
      case 's': { const char* s = va_arg(ap, const char*); while (*s) out(*s++); continue; }
      case 'c': out(char(va_arg(ap, int))); continue;
      case '%': out('%'); continue;
      case 'd': case 'u': case 'x': {
        unsigned long long v;
        if (*fmt == 'd') {
          long long sv = longs >= 2 ? va_arg(ap, long long) : longs ? va_arg(ap, long) : va_arg(ap, int);
          neg = sv < 0;
          v = neg ? 0ull - static_cast<unsigned long long>(sv) : static_cast<unsigned long long>(sv);
        } else {
          v = longs >= 2 ? va_arg(ap, unsigned long long) : longs ? va_arg(ap, unsigned long) : va_arg(ap, unsigned);
        }
        const unsigned base = (*fmt == 'x') ? 16 : 10;
        do { tmp[len++] = "0123456789abcdef"[v % base]; v /= base; } while (v);
        if (neg) out('-');
        for (int pad = width - len - (neg ? 1 : 0); pad > 0; --pad) out(zero ? '0' : ' ');
        while (len) out(tmp[--len]);
        continue;
      }
      default: out('?'); continue;
    }
  }
  if (cap) buf[n < cap ? n : cap - 1] = 0;
  return int(n);
}

int snprintf(char* buf, size_t cap, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vsnprintf(buf, cap, fmt, ap);
  va_end(ap);
  return r;
}

}  // extern "C"

// ---- C++ runtime hooks ------------------------------------------------------

void* operator new(size_t n) { return malloc(n); }
void* operator new[](size_t n) { return malloc(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }

namespace std {
void __throw_bad_alloc() { __builtin_trap(); }
void __throw_length_error(const char*) { __builtin_trap(); }
void __throw_logic_error(const char*) { __builtin_trap(); }
void __throw_out_of_range(const char*) { __builtin_trap(); }
void __throw_out_of_range_fmt(const char*, ...) { __builtin_trap(); }
void __throw_bad_array_new_length() { __builtin_trap(); }
}  // namespace std

// libstdc++ declares std::string's out-of-line members as extern templates
// and expects them from libstdc++.so; instantiate them here instead.
template class std::basic_string<char>;
