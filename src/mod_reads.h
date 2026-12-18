#pragma once
#include "../include/ufc3/mod_api.h"
#include <functional>

namespace ufc3_mod {
struct ReadScope {
  using Character = std::function<uint32_t(int)>;
  using MapWord = std::function<const uint8_t*(uint32_t, bool)>;
  uint32_t fighterBytes;
  Character character;
  MapWord map;
  static inline thread_local ReadScope* current{};
  ReadScope(uint32_t bytes, Character c, MapWord m)
      : fighterBytes(bytes), character(std::move(c)), map(std::move(m)) { current=this; }
  ~ReadScope() { current=nullptr; }
};

inline int32_t __cdecl ReadWord(int32_t side, uint32_t offset, uint32_t* out) {
  if (!out) return 0;
  *out=0;
  auto frame=ReadScope::current;
  if (!frame || side < -1 || side > 1) return 0;
  uint64_t address=offset;
  if (side!=-1) {
    auto ch=frame->character(side);
    if (!ch) return 0;
    address+=ch;
  }
  if (address+3>UINT32_MAX) return 0;
  const bool covered = side != -1 && uint64_t(offset) + sizeof(uint32_t) <= frame->fighterBytes;
  auto p=frame->map(uint32_t(address), covered);
  if (!p) return 0;
  *out=(uint32_t(p[0])<<24) | (uint32_t(p[1])<<16) | (p[2]<<8) | p[3];
  return 1;
}
inline constexpr Ufc3ReadsV1 reads{sizeof(Ufc3ReadsV1),1,ReadWord};
}
