#pragma once

#include "direct_fight_spec.h"
#include "legend_fights.h"

REXCVAR_DEFINE_BOOL(ufc3_pad_trace, false, "ufc3",
                    "Log both resolved fighter pads during an offline direct match ([director-pad])");

REXCVAR_DEFINE_STRING(
    ufc3_direct_fight, "", "ufc3",
    "Direct start: mode:exhibition|practice,red:<id>,blue:<id>,class:hw,rules:ufc,pad:none|red|blue|both");
REX_EXTERN(__imp__sub_828EF838);
REX_EXTERN(__imp__sub_82A12590);
REX_EXTERN(sub_82ED6BC8);
REX_EXTERN(sub_829C2DB8);
REX_EXTERN(sub_82A48E40);
REX_EXTERN(sub_823C41F8);
REX_EXTERN(sub_82EE9BB0);

namespace ufc3_direct {
using ufc3_quick::kCorner;
using ufc3_quick::kSettings;
using ufc3_quick::L32;
using ufc3_quick::S32;
constexpr uint32_t kTitle = 0xFABC0263;
enum class State { Off, Boot, Profile, Loading };
inline std::atomic<State> state = State::Off;
inline Spec spec;
inline unsigned menus = 0;

inline uint32_t LoadScene() { return spec.practice ? 0xA2A9510A : 0x21BC1C45; }

inline void Reject(const char* reason) {
  state = State::Off;
  REXLOG_WARN("[direct] reject {}", reason);
}

inline bool HasProfile() {
  auto* ks = rex::Runtime::instance()->kernel_state();
  if (!ks || !ks->user_profile()) return false;
  const auto file = ufc3_paths::UserDataRoot() / fmt::format("{:016X}", ks->user_profile()->xuid()) /
                    fmt::format("{:08X}", ks->title_id()) / "00000001" / "UFC2012_SYSTEM_DATA" / "SYSTEM.DAT";
  return ufc3_save::CheckFile(file) == ufc3_save::Health::kGood;
}

inline void Arm() {
  const auto& text = REXCVAR_GET(ufc3_direct_fight);
  if (text.empty()) return;
  REXLOG_INFO("[direct] request");
  if (!rex::cvar::GetFlagByName("input_script").empty() ||
      !REXCVAR_GET(ufc3_quick_fight).empty() || !REXCVAR_GET(ufc3_menu_walk).empty() ||
      !REXCVAR_GET(ufc3_test_pad_script).empty() || REXCVAR_GET(ufc3_test_career_quickwin)) {
    rex::cvar::SetFlagByName("input_script", "");
    rex::cvar::SetFlagByName("ufc3_quick_fight", "");
    rex::cvar::SetFlagByName("ufc3_menu_walk", "");
    rex::cvar::SetFlagByName("ufc3_test_pad_script", "");
    rex::cvar::SetFlagByName("ufc3_test_career_quickwin", "false");
    return Reject("conflicting automation");
  }
  auto parsed = Parse(text);
  if (!parsed) return Reject("invalid preset");
  spec = *parsed;
  state = State::Boot;
}

// Created fighters live in the profile. Ask Exhibition for its CAF page only.
inline bool CreatedFighter(PPCContext& ctx, uint8_t* base, uint32_t db, int id, uint32_t info) {
  std::memset(base + info, 0, 416);
  S32(base, info + 40, spec.pride);
  PPCContext call = ctx;
  call.r3.u64 = info;
  call.r4.u64 = db;
  call.r5.u64 = spec.cls;
  call.r6.u64 = 4;
  call.r7.u64 = 0;
  sub_82EF6038(call, base);
  const auto entries = L32(base, info), count = L32(base, info + 12);
  if (!entries) return false;
  uint32_t found = 0;
  if (count <= 150 && ufc3_quick::Readable(base, entries, 416 * count)) {
    for (unsigned i = 0; i < count; ++i) {
      const auto row = entries + i * 416;
      if (L32(base, row + 396) != uint32_t(id)) continue;
      if (found) { found = 0; break; }
      found = row;
    }
  }
  if (found) std::memcpy(base + info, base + found, 416);
  call = ctx;
  call.r3.u64 = entries;
  call.r4.u64 = 2;
  sub_8279DFD0(call, base);
  return found != 0;
}

inline bool Fighters(PPCContext& ctx, uint8_t* base, uint32_t scratch) {
  namespace t = ufc3_titles;
  using ufc3_quick::Readable;
  const auto db = L32(base, t::kDbPtr);
  if (!Readable(base, db, 4)) return false;
  const auto table = L32(base, db);
  if (!Readable(base, table, 16)) return false;
  const auto n = L32(base, table);
  if (!n || n > 4000 || !Readable(base, table, 16 + n * t::kRecSize)) return false;
  std::vector<Candidate> rows;
  for (unsigned i = 0; i < n; ++i) {
    const uint32_t r = table + 16 + i * t::kRecSize;
    int id = t::L16(base, r);
    if (IsCaf(id) || (id != spec.red && id != spec.blue)) continue;
    if (!t::PickRange(id) || id >= 1300 || !(t::L16(base, r + 2) & 0x8000)) return false;
    rows.push_back({id, t::PickClass(L32(base, r + 0x58), spec.pride ? t::kPride : t::kUfc)});
  }
  for (int i = 0; i < 2; ++i) {
    const uint32_t info = scratch + 416 * i;
    const int id = i ? spec.blue : spec.red;
    if (IsCaf(id)) {
      if (!CreatedFighter(ctx, base, db, id, info)) return false;
      continue;
    }
    if (!UniquePick(rows, id, spec.cls)) return false;
    PPCContext call = ctx;
    call.r3.u64 = info;
    sub_82ECF0E8(call, base);
    call = ctx;
    call.r3.u64 = db;
    call.r4.u64 = id;
    call.r5.u64 = info;
    call.r6.u64 = 1;
    sub_82EDBBD8(call, base);
    if (!call.r3.u32) return false;
    call = ctx;
    call.r3.u64 = info;
    call.r4.u64 = call.r5.u64 = 1;
    sub_82ED1790(call, base);
    if (!call.r3.u32) return false;
    // Exhibition list builder writes the selection ID after the 396-byte info.
    S32(base, info + 396, id);
  }
  return true;
}

inline void TryLoad(PPCContext& ctx, uint8_t* base) {
  const uint32_t flow = ctx.r3.u32;
  const auto sys = L32(base, ufc3_first_run::kSystemDataPtr);
  if (!L32(base, ufc3_first_run::kSaveWrapperPtr) || !sys ||
      (L32(base, sys + ufc3_first_run::kFlagsOffset) & 0x20))
    return Reject("complete initial setup first");
  if (!ufc3_menus::FlowNode(base, LoadScene())) return Reject("fight loader unavailable");
  const uint32_t scratch = REX_KERNEL_MEMORY()->SystemHeapAlloc(2 * 416);
  if (!scratch) return Reject("no scratch memory");
  struct Release {
    uint32_t addr;
    ~Release() { REX_KERNEL_MEMORY()->SystemHeapFree(addr); }
  } release{scratch};
  for (int pad : {spec.red_pad, spec.blue_pad}) {
    if (pad < 0) continue;
    S32(base, scratch, 0);
    PPCContext poll = ctx;
    poll.r3.u64 = pad;
    poll.r4.u64 = scratch;
    sub_823C41F8(poll, base);
    // The SDK fallback reports a connected, idle pad 0 with an all-zero packet.
    if (poll.r3.u32 || !L32(base, scratch)) return Reject(pad ? "missing gamepad 2" : "missing gamepad 1");
  }
  if (!Fighters(ctx, base, scratch)) return Reject("unavailable fighter or class");
  REXLOG_INFO("[direct] ready");
  PPCContext call = ctx;
  call.r4.u64 = spec.pride;
  __imp__sub_828F0A18(call, base);
  if (spec.practice) {
    // Stock Practice preset 18 (kind 13, one untimed round).
    auto* rules = base + kSettings + ufc3_quick::kRuleBlock;
    std::memcpy(rules, base + ufc3_titles::kPresetTable + 14 * 18, 14);
    rules[2] = spec.pride;
  }
  base[kSettings + ufc3_quick::kClassByte] = uint8_t(spec.cls);
  if (!spec.practice) ufc3_legend::SeedMatchOptions(base, spec.pride);
  S32(base, kSettings + 4, uint32_t(spec.red_pad));
  S32(base, kSettings + kCorner + 4, uint32_t(spec.blue_pad));
  call = ctx;
  call.r3.u64 = scratch;
  call.r4.u64 = scratch + 416;
  if (spec.practice) {
    // Practice confirm sets the fighters, gym and loading wipe together.
    sub_82A48E40(call, base);
  } else {
    sub_829C2DB8(call, base);
    call = ctx;
    call.r3.u64 = kSettings;
    call.r4.u64 = spec.pride ? 20 : 7;
    call.r5.u64 = 0;
    call.r6.u64 = 16;
    sub_82ED9C08(call, base);
    uint32_t ref = 507;
    if (!spec.pride) {
      call = ctx;
      sub_827A87D0(call, base);
      ref = L32(base, ufc3_ref::kStockTable + 4 * (call.r3.u32 % 6));
    }
    S32(base, kSettings + ufc3_quick::kRefField, ref * 100);
    call = ctx;
    call.r3.u64 = L32(base, ufc3_first_run::kSaveWrapperPtr);
    call.r4.s64 = -1;
    // Exhibition venue confirm starts the wipe the loader waits for.
    call.r5.u64 = 1;
    call.r6.u64 = 27;
    call.r7.u64 = 0;
    sub_82EE9BB0(call, base);
  }
  // Replace the pending "next from title" with an explicit scene request.
  ufc3_quick::S16(base, flow + 76, 3);
  S32(base, flow + 80, LoadScene());
  state = State::Loading;
  REXLOG_INFO("[direct] load");
}

inline void TitleSwap(int red, int blue) {
  if (state == State::Loading && !spec.practice && spec.red == red && spec.blue == blue) spec.SwapCorners();
}

inline constexpr uint32_t kLiveCharacterBytes = 27748;
inline uint32_t LiveCharacter(uint8_t* base, uint32_t match, int corner) {
  const auto ch = ufc3_rules::YcChar(base, match, corner);
  if (!ufc3_ai_act::Ptr(ch) || !ufc3_quick::Readable(base, ch, kLiveCharacterBytes)) return 0;
  return int(L32(base, ch + 1644) / 100) == (corner ? spec.blue : spec.red) ? ch : 0;
}

inline std::atomic<uint32_t> tracedMatch{};
inline bool Recording() { return tracedMatch.load() != 0; }

inline uint32_t TraceMatch(uint8_t* base) {
  const auto m = tracedMatch.load();
  if (!m) return 0;
  if (L32(base, ufc3_quick::kMatchPtr) != m || !ufc3_quick::Readable(base, m, 15836) ||
      rex::cvar::GetFlagByName("ufc3_online_mode") == "true" || !REXCVAR_GET(ufc3_pad_trace)) {
    tracedMatch = 0;
    return 0;
  }
  const auto phase = int32_t(L32(base, m + ufc3_quick::kMatchPhase));
  if (phase >= 400 && phase < 500) tracedMatch = 0;
  const float tick = ufc3_rules::LF(base, m + 15832);
  return phase == -1 && !L32(base, m + 712) && std::isfinite(tick) && tick >= 0 ? m : 0;
}

inline std::string MoveClock(uint8_t* base) {
  if (auto m = TraceMatch(base))
    return fmt::format(" round={} tick={}", L32(base, m+732)+1, ufc3_rules::LF(base, m+15832));
  return {};
}

// Log the game's XInput result before any overlays or input overrides.
inline void TraceController(uint8_t* base, unsigned user, uint32_t state, uint32_t status) {
  if (!Recording()) return;
  const int role = int(user) == spec.blue_pad ? 1 : int(user) == spec.red_pad ? 2 : 0;
  if (!role && status) return;
  const auto m = TraceMatch(base);
  if (!m) return;
  const auto tick = ufc3_rules::LF(base, m + 15832);
  const auto round = L32(base, m + 732) + 1;
  if (status || !ufc3_quick::Readable(base, state, 16)) {
    REXLOG_INFO("[fight-pad-missing] {} {} p{} {} {}", round, tick, role, user, status);
    return;
  }
  auto stick = [&](int off) { return int16_t(ufc3_quick::L16(base, state + off)); };
  REXLOG_INFO("[fight-pad] {} {} p{} {} {} {:04X} {} {} {} {} {} {}", round, tick, role, user,
              L32(base, state), ufc3_quick::L16(base, state + 4), base[state+6], base[state+7],
              stick(8), stick(10), stick(12), stick(14));
}

// Observe the original event before any scoring adjustments.
inline void TraceStat(uint8_t* base, const PPCContext& ctx) {
  const auto m = TraceMatch(base);
  if (!m || ctx.r4.u32 > 1 || !ufc3_quick::Readable(base, ctx.r3.u32, 292) ||
      !L32(base, ctx.r3.u32 + 288)) return;
  REXLOG_INFO("[fight-stat] {} {} p{} {} {}", L32(base, m+732)+1, ufc3_rules::LF(base, m+15832),
              2-ctx.r4.u32, ctx.r5.u32, ctx.f1.f64);
}

inline void TracePads(uint8_t* base) {
  const auto m = TraceMatch(base);
  if (!m) return;
  const float tick = ufc3_rules::LF(base, m + 15832);
  static uint64_t frame = 0;
  ++frame;
  for (int i : {0, 1}) {
    const int corner = 1 - i;
    const auto ch = LiveCharacter(base, m, corner);
    const auto pad = ch ? L32(base, ch + 17004) : 0;
    if (!ufc3_ai_act::Ptr(pad) || !ufc3_quick::Readable(base, pad, 440)) {
      REXLOG_INFO("[fight-gap] {} {} p{} {}", L32(base,m+732)+1, tick, i+1, frame);
      continue;
    }
    auto axis = [&](int offset) {
      const float v = ufc3_rules::LF(base, pad + offset);
      return std::isfinite(v) ? int(std::round(std::clamp(v, -1.f, 1.f) * 100)) : 0;
    };
    REXLOG_INFO("[director-pad] p{} {} {} {} {:08X} {} {} {} {} {} {} round={} frame={} ground={}",
                i+1, ufc3_ai_act::CpuCorner(base, corner) ? "cpu" : "human", tick,
                ufc3_rules::YcPos(base, ch), L32(base, pad + 436), axis(160), axis(164), axis(376), axis(380),
                L32(base, pad + 200), L32(base, pad + 416), L32(base,m+732)+1, frame, ufc3_rules::YcGroundSide(base,ch));
  }
}

inline void Observe(uint8_t* base) {
  if (tracedMatch) TracePads(base);
  if (state != State::Loading) return;
  const auto m = L32(base, ufc3_quick::kMatchPtr);
  if (!m || !ufc3_quick::Readable(base, m, 15836)) return;
  static float prev = -1;
  static int up = 0;
  const float elapsed = std::bit_cast<float>(L32(base, m + 15832));
  const auto phase = int32_t(L32(base, m + ufc3_quick::kMatchPhase));
  auto paused = L32(base, m + 712), round = L32(base, m + 732);
  if (!std::isfinite(elapsed) || round || phase != -1) {
    Reject("round one did not start");
    return;
  }
  const int a = int32_t(L32(base, kSettings + 4)), b = int32_t(L32(base, kSettings + kCorner + 4));
  const auto stage = spec.practice ? 30u : (spec.pride ? 20u : 7u);
  if (!Matches(spec, L32(base, kSettings) / 100, L32(base, kSettings + kCorner) / 100, a, b) ||
      menus || ufc3_quick::g_automated_inputs.load() || ufc3_titles::GameMode(base) != (spec.practice ? 17 : ufc3_titles::kModeExhibition) ||
      (spec.practice && ufc3_quick::L16(base, kSettings + ufc3_quick::kRuleBlock) != 13) ||
      base[kSettings + ufc3_quick::kRuleBlock + 2] != spec.pride ||
      base[kSettings + ufc3_quick::kClassByte] != spec.cls || L32(base, kSettings + 0x32914) != stage)
    return Reject("unexpected match setup");
  if (prev == elapsed) return;
  if (prev < 0) {
    REXLOG_INFO("[direct] setup {} {} {} {} {} {} {} {}", ufc3_titles::GameMode(base),
                L32(base, kSettings) / 100, L32(base, kSettings + kCorner) / 100, a, b,
                int(base[kSettings + ufc3_quick::kRuleBlock + 2]),
                int(base[kSettings + ufc3_quick::kClassByte]), L32(base, kSettings + 0x32914));
  }
  REXLOG_INFO("[direct] clock {} {} {} {} {} {}", phase, paused, round, elapsed, a, b);
  up = !paused && prev >= 0 && elapsed > prev ? up + 1 : 0;
  prev = elapsed;
  if (up >= 2) {
    if (!LiveCharacter(base, m, 0) || !LiveCharacter(base, m, 1))
      return Reject("unexpected live fighter");
    state = State::Off;
    if (ufc3_mod::Enabled()) {
      ufc3_mod::generation = GetTickCount64();
      ufc3_mod::bound = m;
    }
    REXLOG_INFO("[direct] bell {:.2f} {} {} {} {}", ufc3_quick::Since(), menus,
                ufc3_quick::g_automated_inputs.load(), L32(base, kSettings) / 100,
                L32(base, kSettings + kCorner) / 100);
    if (REXCVAR_GET(ufc3_pad_trace)) {
      tracedMatch = m;
      TracePads(base);
    }
  }
}
}  // namespace ufc3_direct

extern "C" REX_FUNC(sub_82A12590) {
  uint32_t title = ctx.r3.u32;
  __imp__sub_82A12590(ctx, base);
  if (ufc3_direct::state != ufc3_direct::State::Profile) return;
  // Keep the title's storage and profile initialization, skipping only its Start and notice states.
  PPCContext user = ctx;
  user.r3.u64 = 0;
  sub_82ED6BC8(user, base);
  ufc3_quick::S32(base, title + 136, 6);
}

extern "C" REX_FUNC(sub_828EF838) {
  using namespace ufc3_direct;
  if (state != State::Off) {
    auto target = L32(base, ctx.r3.u32 + 92);
    REXLOG_INFO("[direct] target {:08X}", target);
    if (target == kTitle && state == State::Boot) {
      if (HasProfile())
        state = State::Profile;
      else
        Reject("complete initial setup first");
    } else if (target != LoadScene() || state != State::Loading) {
      ++menus;
      Reject("unexpected scene");
    }
  }
  __imp__sub_828EF838(ctx, base);
}
void ufc3_direct_title(PPCContext& ctx, uint8_t* base) {
  if (ufc3_direct::state != ufc3_direct::State::Profile) return;
  uint32_t t = ctx.r3.u32;
  auto s = ufc3_quick::L32(base, t + 136);
  if (s == 7) ufc3_quick::S32(base, t + 136, 10);
}

// Opening playlist. Return the native end-of-list result before requesting a movie.
REX_EXTERN(__imp__sub_82283300);
void ufc3_direct_movie(PPCContext& ctx, uint8_t* base) {
  if (ufc3_direct::state == ufc3_direct::State::Boot)
    ctx.r3.u64 = 0;
  else
    __imp__sub_82283300(ctx, base);
}
REX_EXTERN(__imp__sub_828F4288);
extern "C" REX_FUNC(sub_828F4288) {
  using namespace ufc3_direct;
  const uint32_t f = ctx.r3.u32;
  if (state == State::Profile && !L32(base, f + 64) && ufc3_quick::L16(base, f + 76) == 1 &&
      L32(base, f + 80) == kTitle)
    TryLoad(ctx, base);
  __imp__sub_828F4288(ctx, base);
}

// The Exhibition and round loaders both query presentation availability. PRIDE still needs
// the arena setup in the first loader. Suppress its matchup only in the round loader.
inline bool ufc3_direct_skip_presentation(uint32_t lr) {
  using namespace ufc3_direct;
  if (state != State::Loading || spec.practice) return false;
  if (lr >= 0x82224FF8 && lr < 0x82225C60) return true;
  return !spec.pride && ((lr >= 0x822298D0 && lr <= 0x8222F0EC) || lr == 0x82ED09DC);
}
REX_EXTERN(sub_82EE8998);
REX_EXTERN(__imp__sub_82ED08E0);
extern "C" REX_FUNC(sub_82ED08E0) {
  // PRIDE normally dismisses its loading screen inside the matchup branch at 822256E4.
  if (ctx.lr == 0x82225614 && ufc3_direct::state == ufc3_direct::State::Loading &&
      !ufc3_direct::spec.practice && ufc3_direct::spec.pride) {
    PPCContext call = ctx;
    call.r3.u64 = ufc3_quick::L32(base, ufc3_first_run::kSaveWrapperPtr);
    sub_82EE8998(call, base);
  }
  if (ufc3_direct_skip_presentation(ctx.lr))
    ctx.r3.u64 = 0;
  else
    __imp__sub_82ED08E0(ctx, base);
}
REX_EXTERN(__imp__sub_82ED0808);
extern "C" REX_FUNC(sub_82ED0808) {
  if (ufc3_direct_skip_presentation(ctx.lr))
    ctx.r3.u64 = 0;
  else
    __imp__sub_82ED0808(ctx, base);
}

// A missing intro returns the scene to its wait state. Report accepted with an empty
// queue so the native completion path initializes the fighters, HUD and referee.
void ufc3_direct_intro(PPCContext& ctx, uint8_t* base) {
  if (ufc3_direct::state == ufc3_direct::State::Loading && !ufc3_direct::spec.practice && ctx.lr == 0x82227254) {
    REXLOG_INFO("[direct] bypass intro");
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_822B9598(ctx, base);
}
