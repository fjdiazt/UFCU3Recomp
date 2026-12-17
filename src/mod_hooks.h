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

inline uint32_t Wheel(uint8_t* base, uint32_t fighter) {
  if (!Range(base,fighter,21804)) return 0;
  const auto owner = L32(base,fighter+21800);
  if (!owner || !Range(base,owner,1260)) return 0;
  const auto root = owner+952;
  return L32(base,root+304) && L32(base,root+300)==1 ? root : 0;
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
    if (auto root = Wheel(base,p)) s.wheel = root;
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
#if defined(SVR_NATIVE_RENDERER)
  if (bd::gpu::FootEnabled()) bd::gpu::ObserveRoster(base, fight.Snapshot().generation);
#endif
}

inline bool Live(uint8_t* base, uint32_t m) {
  return Exhibition(base,m) && L32(base,m+15632) == UINT32_MAX &&
         !L32(base,m+712) && !L32(base,m+ufc3_titles::kEndType);
}

inline bool DefendTransition(uint8_t* base, uint32_t move) {
  if (!provider.Ready() || !Range(base,move,116) || L32(base,move+112)) return false;
  const auto m = L32(base,ufc3_titles::kMatchPtr);
  if (!Live(base,m)) return false;
  const auto p = L32(base,move);
  const unsigned i = L32(base,m+380) == p ? 0 : 1;
  const auto q = L32(base,m+380+4*(1-i));
  const auto generation = fight.Eligible(m,p,i+1);
  if (!generation || fight.Eligible(m,q,2-i) != generation ||
      !Identity(base,m,p,i) || !Identity(base,m,q,1-i) ||
      !Range(base,p,22080) || !Range(base,q,22080) ||
      L32(base,p+21800) != move-32 || Wheel(base,p) || Wheel(base,q)) return false;
  bool block = false;
  provider.WithControls([&](auto controls) {
    block = BlockTransition(generation,i,ufc3_rules::YcPos(base,p),ufc3_rules::YcPos(base,q),controls);
  });
  if (block && REXCVAR_GET(ufc3_move_trace))
    REXLOG_INFO("[movetrace] blocked transition by {} at {}",i ? "blue" : "red",ufc3_rules::YcPos(base,p));
  return block;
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

inline unsigned WheelOwner(uint8_t* base, uint32_t root, uint32_t generation) {
  auto m = L32(base,ufc3_titles::kMatchPtr);
  if (!root || !generation || !Live(base,m)) return 0;
  for (unsigned i = 0; i < 2; ++i) {
    auto p = L32(base,m+380+4*i);
    if (fight.Eligible(m,p,i+1) == generation && Identity(base,m,p,i) && Wheel(base,p) == root)
      return i == 1 ? 1 : 2; // Blue P1, red P2.
  }
  return 0;
}

inline bool Active(uint8_t* base, uint32_t root) {
  return Unresolved(int32_t(L32(base,root+148)),std::bit_cast<float>(L32(base,root+284)));
}

inline bool Hold(uint32_t root, uint32_t scorer = 0) {
  if (!provider.Ready()) return false;
  const auto held = fight.Holding(scorer);
  if (!held) return false;
  auto base = REX_KERNEL_MEMORY()->virtual_membase();
  return WheelOwner(base,root,held) && Active(base,root);
}

inline void DirectSubmission(uint8_t* base, uint32_t root) {
  const auto generation = fight.Snapshot().generation;
  const auto owner = WheelOwner(base,root,generation);
  if (!owner || !Active(base,root)) return;
  const auto step = fight.TakeStep(root,generation);
  if (!step.action) return;
  if (step.action == UFC3_SUB_CANCEL) {
    ufc3_quick::S32(base,root+284,0); // Let the normal timeout handler unwind both fighters.
    return;
  }
  const bool gradual = step.action == UFC3_SUB_P1 || step.action == UFC3_SUB_P2;
  const bool attack = gradual ? (step.action == UFC3_SUB_P1) == (owner == 1)
                              : step.action == UFC3_SUB_FINISH;
  // The game derives the HUD and outcome from the two totals. One second is 60 fight ticks.
  const auto address = root + (attack ? 56 : 84);
  const float points = std::bit_cast<float>(L32(base,address));
  const float delta = gradual ? 0.75f * (std::min)(step.ticks, 6.f) : 201.f;
  if (std::isfinite(points) && delta > 0)
    ufc3_quick::S32(base,address,std::bit_cast<uint32_t>(points + delta));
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

bool ufc3_mod_hide_submission_hud() {
  return ufc3_mod::provider.Ready() && ufc3_mod::fight.HideSubmissionHud();
}

// Resolve a pending success (1) as the stock defense (2) before the game commits the move.
REX_EXTERN(__imp__sub_82DD2D48);
extern "C" REX_FUNC(sub_82DD2D48) {
  const auto proposed = ctx.r4.u32;
  if (proposed == 1 && ufc3_mod::DefendTransition(base,ctx.r3.u32)) ctx.r4.u64 = 2;
  if (auto m = ufc3_direct::TraceMatch(base); m && ufc3_mod::Range(base, ctx.r3.u32, 4)) {
    auto attacker = ufc3_mod::L32(base,ctx.r3.u32);
    for (int corner : {0,1}) {
      if (attacker && attacker == ufc3_direct::LiveCharacter(base,m,corner))
        REXLOG_INFO("[fight-transition] {} {} p{} {} {}", ufc3_mod::L32(base,m+732)+1,
                    ufc3_rules::LF(base,m+15832), 2-corner, proposed, ctx.r4.u32);
    }
  }
  __imp__sub_82DD2D48(ctx,base);
}

// The reversal starts before outcome 3 is recorded. Take the stock block branch instead.
REX_EXTERN(__imp__sub_82904660);
extern "C" REX_FUNC(sub_82904660) {
  const auto move = ctx.lr == 0x82DB3EE0 ? ctx.r29.u32 : ctx.lr == 0x82DC5C50 ? ctx.r27.u32 : 0;
  __imp__sub_82904660(ctx,base);
  if (move && ctx.r3.u8 && ufc3_mod::DefendTransition(base,move)) ctx.r3.u64 = 0;
}

void ufc3_mod_submission_step(PPCRegister& root) {
  if (ufc3_mod::provider.Ready()) ufc3_mod::DirectSubmission(REX_KERNEL_MEMORY()->virtual_membase(),root.u32);
}

void ufc3_mod_submission_escape(PPCRegister& root, PPCRegister& alternate) {
  using namespace ufc3_mod;
  if (!provider.Ready()) return;
  const auto generation = fight.Snapshot().generation;
  const int action = fight.Escape(root.u32,generation);
  if (!action) return;
  auto base = REX_KERNEL_MEMORY()->virtual_membase();
  if (WheelOwner(base,root.u32,generation) && int32_t(L32(base,root.u32+148)) <= -100)
    alternate.u64 = action == UFC3_SUB_REVERSE;
}
