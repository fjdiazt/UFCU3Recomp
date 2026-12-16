#pragma once
#include "mod_fight.h"
#include <bit>

namespace ufc3_mod {
using ufc3_quick::L32;

inline bool Range(uint8_t* base, uint32_t p, uint32_t n) {
  return p <= UINT32_MAX - n && ufc3_quick::Readable(base, p, n);
}

inline bool Exhibition(uint8_t* base, uint32_t m) {
  auto mode = L32(base, ufc3_titles::kModePtr);
  return Range(base, mode, 13) && base[mode+12] == 3 &&
         L32(base, ufc3_titles::kMatchPtr) == m && Range(base, m, 15852) &&
         rex::cvar::GetFlagByName("ufc3_online_mode") != "true";
}

inline bool Identity(uint8_t* base, uint32_t m, uint32_t p, unsigned i) {
  return L32(base, m+380+4*i) == p && Range(base,p,3932) && L32(base,p+1636) == i;
}

inline SampleData Decode(uint8_t* base) {
  SampleData s{};
  auto m = L32(base, ufc3_titles::kMatchPtr);
  if (!Exhibition(base,m)) return {};
  s.mode = 3;
  s.match = m;
  s.round = L32(base,m+732);
  s.clock = std::bit_cast<float>(L32(base,m+15832));
  s.phase = int32_t(L32(base,m+15632));
  s.paused = L32(base,m+712) != 0;
  s.ended = L32(base,m+ufc3_titles::kEndType) || s.phase >= 10000 || (s.phase >= 200 && s.phase < 400) ||
            (s.phase >= 500 && s.phase < 600);
  for (unsigned i = 0; i < 2; ++i) {
    auto p = s.fighter[i] = L32(base,m+380+4*i);
    if (!Identity(base,m,p,i)) return {};
    auto& st = s.stats[i];
    st.stamina = std::bit_cast<float>(L32(base,p+3872));
    st.cap = std::bit_cast<float>(L32(base,p+3868));
    for (unsigned z = 0; z < 7; ++z) {
      st.maximum[z] = int32_t(L32(base,p+3876+4*z));
      st.current[z] = int32_t(L32(base,p+3904+4*z));
    }
  }
  if (m != L32(base,ufc3_titles::kMatchPtr) || !Identity(base,m,s.fighter[0],0) ||
      !Identity(base,m,s.fighter[1],1)) return {};
  return s;
}

void Sample(uint8_t* base) {
  provider.WithControls([&](auto controls) { fight.Update(Decode(base), controls); });
}

inline bool Live(uint8_t* base, uint32_t m) {
  return Exhibition(base,m) && L32(base,m+15632) == UINT32_MAX &&
         !L32(base,m+712) && !L32(base,m+ufc3_titles::kEndType);
}

inline void Loss(PPCRegister& mask, unsigned side, uint32_t p, uint32_t m, unsigned resource) {
  if (!provider.Ready()) return;
  auto base = REX_KERNEL_MEMORY()->virtual_membase();
  auto generation = fight.Eligible(m,p,side);
  if (!generation || !Live(base,m) || !Identity(base,m,p,side-1)) return;
  provider.WithControls([&](auto controls) {
    mask.u32 = FilterAll(mask.u32,side,resource,generation,controls);
  });
}

inline bool Hold(uint32_t root, uint32_t scorer = 0) {
  if (!provider.Ready()) return false;
  const auto held = fight.Holding(scorer);
  if (!held) return false;
  auto base = REX_KERNEL_MEMORY()->virtual_membase();
  auto m = L32(base,ufc3_titles::kMatchPtr);
  if (!Live(base,m) || !Range(base,root,308)) return false;
  for (unsigned i = 0; i < 2; ++i) {
    auto p = L32(base,m+380+4*i);
    auto generation = fight.Eligible(m,p,i+1);
    if (generation != held || !Identity(base,m,p,i) || !Range(base,p,21804)) continue;
    auto owner = L32(base,p+21800);
    if (!Range(base,owner,1260) || owner+952 != root) continue;
    return L32(base,root+304) && L32(base,root+300) == 1 &&
           Unresolved(int32_t(L32(base,root+148)),std::bit_cast<float>(L32(base,root+284)));
  }
  return false;
}
} // namespace ufc3_mod

void ufc3_mod_stamina_cap(PPCRegister& mask, PPCRegister& bit, PPCRegister& fighter, PPCRegister& match) {
  ufc3_mod::Loss(mask,bit.u32,fighter.u32,match.u32,8);
}

void ufc3_mod_stamina(PPCRegister& mask, PPCRegister& bit, PPCRegister& fighter, PPCRegister& match) {
  ufc3_mod::Loss(mask,bit.u32,fighter.u32,match.u32,0);
}

void ufc3_mod_zone(PPCRegister& mask, PPCRegister& bit, PPCRegister& fighter, PPCRegister& match,
                   PPCRegister& zone, PPCRegister& delta) {
  if (zone.u32 < 7 && delta.s32 < 0) ufc3_mod::Loss(mask,bit.u32,fighter.u32,match.u32,zone.u32+1);
}

// Adjust only the local clock operands used for the bell and the two HUD paths.
void ufc3_mod_round_clock(PPCRegister& elapsed, PPCRegister& match) {
  if (!ufc3_mod::provider.Ready()) return;
  auto base = REX_KERNEL_MEMORY()->virtual_membase();
  if (ufc3_mod::Exhibition(base,match.u32) && !ufc3_mod::L32(base,match.u32+ufc3_titles::kEndType))
    elapsed.f64 = ufc3_mod::fight.Clock(match.u32,ufc3_mod::L32(base,match.u32+732),elapsed.f64);
}

void ufc3_mod_wheel_step(PPCRegister& delta, PPCRegister& wheel) {
  if (wheel.u32 >= 168 && ufc3_mod::Hold(wheel.u32-168)) delta.f64 = 0;
}

// Both accumulators keep the fighter earning points in r30, regardless of wheel ownership.
bool ufc3_mod_wheel_hold(PPCRegister& root, PPCRegister& scorer) {
  return scorer.u32 && ufc3_mod::Hold(root.u32, scorer.u32);
}
