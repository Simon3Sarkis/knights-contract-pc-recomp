// Do the host's memcpy / memset give what the game's translated ones give (src/kc_memory.cpp)? No game: the two generated functions, copied into
// work/memtest_functions.inc (never in the repository), run on a block of memory beside the host's, with random places and lengths.
#include "knightscontract_pch.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#endif
namespace plain { 
#include "memtest_functions.inc"
}
int main() {
  const size_t size = 0x100000000ull;
#ifdef _WIN32
  uint8_t* base = (uint8_t*)VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
  for (uint64_t a : {0x40000000ull, 0x40100000ull, 0x70000000ull}) VirtualAlloc(base + a, 0x100000, MEM_COMMIT, PAGE_READWRITE);
#endif
  std::mt19937 rng(20261223); std::vector<uint8_t> a(0x40000), b(0x40000);
  long bad = 0, n = 0;
  auto call = [&](void (*fn)(PPCContext&, uint8_t*), uint32_t r3, uint32_t r4, uint32_t r5) {
    PPCContext ctx{}; ctx.r1.u64 = 0x70080000; ctx.r3.u64 = r3; ctx.r4.u64 = r4; ctx.r5.u64 = r5; fn(ctx, base); return ctx.r3.u32; };
  const uint32_t A = 0x40000000, B = 0x40100000;
  for (int round = 0; round < 200000; ++round) {
    const uint32_t len = rng() % 8 ? rng() % 600 : rng() % 0x8000, to = rng() % 300, from = rng() % 300;
    for (uint32_t i = 0; i < 64; ++i) base[A + rng() % 0x10000] = uint8_t(rng());
    if (round % 3 < 2) {  // copy: apart, or overlapping downwards
      const uint32_t src = A + from, dst = round % 3 ? (A + (to < from ? to : from)) : B + to;
      std::memcpy(a.data(), base + (round % 3 ? A : B), 0x9000);
      const uint32_t off = dst - (round % 3 ? A : B);
      std::vector<uint8_t> want(base + src, base + src + len);
      const uint32_t r = call(plain::t_sub_8269AB30, dst, src, len);
      std::memcpy(a.data() + off, want.data(), len);
      if (r != dst || std::memcmp(a.data(), base + (round % 3 ? A : B), 0x9000)) { if (++bad < 6) printf("copy %x %x %u: differs\n", dst, src, len); }
    } else {
      const uint32_t value = rng(), dst = B + to;
      std::memcpy(a.data(), base + B, 0x9000); std::memset(a.data() + to, int(uint8_t(value)), len);
      const uint32_t r = call(plain::t_sub_8269B110, dst, value, len);
      if (r != dst || std::memcmp(a.data(), base + B, 0x9000)) { if (++bad < 6) printf("fill %x %x %u: differs\n", dst, value, len); }
    }
    ++n;
  }
  printf("%ld calls, %ld differ\n", n, bad);
  using Clock = std::chrono::steady_clock;
  for (uint32_t len : {16u, 64u, 256u, 1024u, 16384u}) {
    const int times = int(40000000 / (len + 200)); double t[4];
    for (int k = 0; k < 4; ++k) {
      const auto start = Clock::now();
      for (int i = 0; i < times; ++i) {
        const uint32_t dst = B + (i & 15) * 4, src = A + (i & 7) * 4;
        if (k == 0) call(plain::t_sub_8269AB30, dst, src, len); else if (k == 1) std::memmove(base + dst, base + src, len);
        else if (k == 2) call(plain::t_sub_8269B110, dst, i, len); else std::memset(base + dst, i, len);
      }
      t[k] = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / times;
    }
    printf("%6u bytes: copy %7.1f -> %6.1f ns, fill %7.1f -> %6.1f ns\n", len, t[0], t[1], t[2], t[3]);
  }
  return bad != 0;
}
