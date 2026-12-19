// ufc3 - ReXGlue Recompiled Project

#include "generated/default/ufc3_init.h"

#include "mod_loader.h"
#include "ufc3_app.h"
void ufc3_direct_intro(PPCContext&, uint8_t*);
void ufc3_direct_movie(PPCContext&, uint8_t*);
void ufc3_direct_title(PPCContext&, uint8_t*);
#include "mod_fight.h"
#include "first_run_save.h"
#include "import_trace.h"
#if defined(SVR_NATIVE_RENDERER)
#include "native/ufc_foot_rig.h"
#endif
#include "save_guard.h"
#include "bare_knuckle.h"
#include "blood.h"
#include "cuts.h"
#include "perf_probe.h"
#include "cutscene_60.h"
#include "legacy_roster.h"
#include "heap_trace.h"
#include "physical_heap.h"
#include "tex_load_trace.h"
#include "fighter_music.h"
#include "unlock_all.h"
#include "caf_points.h"
#include "career_cheats.h"
#include "ultimate_unlock.h"
#include "pride_range.h"
#include "dialogue_trace.h"
#include "audio_capture.h"
#include "dlc_sound_banks.h"
#include "position_guard.h"
#if defined(SVR_NATIVE_RENDERER)
namespace ufc3_quick {
inline bool Readable(uint8_t*,uint32_t,uint32_t);
inline uint32_t L32(uint8_t*,uint32_t);
}
#endif
#include "acce_trace.h"
#include "flare_trace.h"
#include "skip_trace.h"
#include "steady_skin_light.h"
#include "venues.h"
#include "ref_path_trace.h"
#include "career_roster.h"
#include "career_slots.h"  // roster careers past a class list's 30th fighter: slot by fighter ID (SLOT30-EXTRA-SLOTS)
#include "career_dlc.h"
#include "career_hot_trace.h"
#include "quick_fight.h"
#include "gameplay_sliders.h"
#include "titles.h"
#include "test_pad.h"
#include "ai_sliders.h"
#include "rules.h"
#include "clock_hide.h"
#include "pride_matchup.h"  // PRIDE venues 56-58: PS2-style matchup lines over the match-up screen (QUEUE PV-MATCHUP-OVERLAY)
#include "pride_crowd.h"  // PRIDE arenas: PS2 crowd bed, start roar, 10-second clapper mixed into the game audio (QUEUE PV-CROWD-SOUND)
#include "stain_clear.h"  // mat blood cleared for every new fight (claude/venue-blood-clear)
#include "cut_look.h"  // cut stamps: trace, rematch clear (claude/blood-cuts-1114)
#include "shorts_blood.h"  // PROOF: blood on the shorts (ufc3_shorts_blood, off)
#include "titles_screen.h"  // Titles screen on the stock leaderboard LDB_BOARD (claude/titles-screen)
#include "yellow_card_telop.h"  // PRIDE yellow card telop over the stall break (PRIDE-YELLOW-CARD-STEP2; after pride_matchup.h + titles_screen.h: text helpers, names)
#include "belt_marks.h"  // select-screen champion marks for WEC / STRIKEFORCE and multi-belt holders (claude/wec-titles)
#include "venue_text.h"  // fighter card record label per venue (claude/venue-record-label; after titles_screen.h: chains its text override)
#include "game_menus.h"  // in-game Gameplay Sliders / rules / titles screens (claude/game-menus)
#include "legend_fights.h"  // LEGEND FIGHTS: career legend rows staged in exhibition (after game_menus.h: chains its hooks)
#include "tour_ow.h"  // open weight in Tournament Mode: TOURNAMENT OPTIONS' WEIGHT CLASS row (QUEUE TOU-OW-ROW)
#include "tour_arena.h"  // Tournament Mode: one arena + referee for the whole bracket (after tour_ow.h: chains its stage pick)
#include "ai_act_rules.h"  // per-fighter CPU strike choice (Player.Act rules from the legend pack file; off without it)
#include "move_trace.h"  // R1: move -> clip -> hit trace + per-fighter clip swap (ufc3_move_trace / ufc3_move_clip_swap, off)
#include "subwheel_trace.h"  // SUBWHEEL-BARS-EXE: callers of 2D quad draws (ufc3_subwheel_trace, off)

#include "direct_fight.h"

// The CPU generator writes contest stick axes after 82BBDE28. Apply input just before it caches the pad.
extern "C" REX_FUNC(sub_82BAE458) {
  const uint32_t brain = ctx.r3.u32, buttons = ctx.r4.u32, axes = ctx.r5.u32;
  const bool generator = ufc3_mod::GeneratorInput(ctx.lr, ctx.r1.u32, buttons, axes);
  counted_82BAE458(ctx, base);
  if (generator) ufc3_mod::ClearInput(base, brain, buttons, axes);
}

namespace ufc3_mod {
namespace aa = ufc3_ai_act;

static RoundClock clockState;
static std::mutex clockLock;
static Ufc3FrameV1 lastLive;

struct SampledFighters {
  uint32_t match{}, address[2]{};
  bool transient{};
};

static Ufc3FrameV1 SampleAi(uint8_t* base, SampledFighters* publish = nullptr) {
  using namespace ufc3_rules;
  Ufc3FrameV1 f{};
  auto m = bound.load();
  if (!m) return f;
  if (publish) publish->match = m;
  f.generation = generation;
  if (aa::R32(base, 0x83574A08) != m || !ufc3_quick::Readable(base, m, 15836)) return f;
  auto phase = int32_t(L32(base,m+15632));
  auto round = L32(base,m+732)+1;
  std::scoped_lock lock(clockLock);
  bool extended = publish ? provider.Round(0,0) : clockState.match == generation;
  if (publish) publish->transient = extended;
  if (!extended && (phase != -1 || round != 1)) return f;
  auto tick = LF(base, m + 15832);
  if (!std::isfinite(tick) || tick < 0 || tick > 10000000) return f;
  f.tick = uint64_t(tick);
  if (extended) {
    const uint32_t state = ufc3_quick::EndPhase(phase) && L32(base,m+ufc3_titles::kEndType)
        ? UFC3_ROUND_FINISHED : phase != -1 ? UFC3_ROUND_BREAK :
          L32(base,m+712) ? UFC3_ROUND_PAUSED : UFC3_ROUND_LIVE;
    if (!publish && (round != clockState.round || state != clockState.state)) return f;
    if (publish && clockState.rematch(f.generation,round,f.tick,state)) {
      f.generation = ++generation;
      BeginMatch();
      REXLOG_INFO("[direct] rematch generation {}", f.generation);
    }
    auto next = clockState;
    auto active = next.update(generation,round,f.tick,state);
    if (!active) return f;
    f.tick = *active;
    if (publish) {
      clockState = next;
      provider.Round(round,state);
    }
    if (state == UFC3_ROUND_FINISHED || state == UFC3_ROUND_BREAK) {
      if (lastLive.generation != generation) return f;
      f = lastLive;
      f.tick = *active;
      f.phase = state == UFC3_ROUND_BREAK ? UFC3_PAUSED : UFC3_ENDED;
      if (publish) publish->transient = false;
      return f;
    }
  }
  Ufc3PositionsV1 coords{uint32_t(ufc3_direct::spec.pride)};
  for (int i : {0, 1}) {
    int c = 1 - i;
    auto ch = ufc3_direct::LiveCharacter(base, m, c);
    if (!ch) return f;
    if (publish) publish->address[i] = ch;
    if (extended && publish) {
      coords.x[i] = LF(base,ch+80);
      coords.z[i] = LF(base,ch+88);
    }
    int id = i ? ufc3_direct::spec.red : ufc3_direct::spec.blue;
    f.fighters[i] = {id, YcPos(base, ch), aa::CpuCorner(base, c)};
    if (YcGroundSide(base, ch) != -1) f.linked = 1;
  }
  f.phase = L32(base, m + 712) ? UFC3_PAUSED : UFC3_LIVE;
  if (extended && publish) {
    lastLive = f;
    if (f.phase == UFC3_LIVE && f.fighters[0].cpu && f.fighters[1].cpu)
      provider.Positions(f,coords);
  }
  return f;
}

// Only the frame callback changes pad assignments, under the AI provider lock.
// The referee and input paths still require an actual pair of CPUs.
static void DebugControllers(PPCContext& ctx, uint8_t* base, const Ufc3FrameV1& f, uint32_t match) {
  using namespace ufc3_direct;
  static struct {
    uint64_t generation;
    uint32_t match, pad[2], fighter[2];
  } saved{};
  const auto callback = provider.DebugReset();
  if (!saved.match && (!callback || !REXCVAR_GET(ufc3_debug_reset))) return;
  const bool eligible = callback && REXCVAR_GET(ufc3_debug_reset) && !spec.practice &&
      f.phase == UFC3_LIVE && f.tick && match && bound == match && aa::R32(base,0x83574A08) == match &&
      ufc3_titles::GameMode(base) == ufc3_titles::kModeExhibition &&
      !L32(base,match+696) && !L32(base,match+700) && !L32(base,match+760) &&
      rex::cvar::GetFlagByName("ufc3_online_mode") != "true";
  const auto op = eligible ? callback(&f,UFC3_RESET_CONTROL) : UFC3_RESET_NONE;
  const bool requested = op == UFC3_RESET_BORROW || op == UFC3_RESET_RETURN_BLUE || op == UFC3_RESET_RETURN_RED;
  const uint32_t corner[] = {kSettings+kCorner,kSettings};
  const uint32_t pads[] = {L32(base,corner[0]+4),L32(base,corner[1]+4)};
  if (!requested && !saved.match) return;
  const bool current = match && aa::R32(base,0x83574A08)==match && generation==f.generation;
  auto assign = [&](int side, uint32_t pad) {
    const auto ch = current ? LiveCharacter(base,match,1-side) : 0;
    if (!ch) return;
    const auto input=L32(base,ch+17004);
    if (!input) return;
    S32(base,corner[side]+4,pad);
    PPCContext call=ctx;
    call.r4.u64=pad;
    if (pad==UINT32_MAX) {
      // Temporary CPU control (82B81A80) keeps the assigned pad at +1652.
      // The controller screen's 82B466B8 still needs that player during the handoff.
      S32(base,ch+1648,pad);
      call.r3.u64=input;
      __imp__sub_82C90408(call,base);
      S32(base,ch+17000,1);
    } else {
      // Rebind the actual input generator as on the controller screen (8311B5F0).
      call.r3.u64=ch;
      __imp__sub_82B965C8(call,base);
    }
    PPCContext clear=ctx;
    clear.r3.u64=input;
    __imp__sub_82C90508(clear,base);
    REXLOG_INFO("[debug-reset] p{} pad={} live={} assigned={} cpu={} tick={}",side+1,int32_t(pad),
                int32_t(L32(base,ch+1648)),int32_t(L32(base,ch+1652)),L32(base,ch+17000),f.tick);
  };
  if (saved.match) {
    if (requested && saved.match==match && saved.generation==f.generation &&
        pads[0]==UINT32_MAX && pads[1]==UINT32_MAX) return;
    // A manual reassignment wins. Never assign the same controller twice.
    for (int i : {0,1}) {
      if (saved.pad[i]!=UINT32_MAX && pads[i]==UINT32_MAX && pads[1-i]!=saved.pad[i] &&
          L32(base,corner[i])==saved.fighter[i] && saved.match==match && saved.generation==f.generation)
        assign(i,saved.pad[i]);
    }
    REXLOG_INFO("[debug-reset] restored pads blue={} red={} tick={}",
                int32_t(L32(base,corner[0]+4)),int32_t(L32(base,corner[1]+4)),f.tick);
    saved={};
    return;
  }
  saved={f.generation,match,{pads[0],pads[1]},{L32(base,corner[0]),L32(base,corner[1])}};
  if (pads[0]==UINT32_MAX && pads[1]==UINT32_MAX) {
    if (op==UFC3_RESET_RETURN_BLUE || op==UFC3_RESET_RETURN_RED)
      saved.pad[op==UFC3_RESET_RETURN_BLUE ? 0 : 1]=0;
  } else {
    for (int i : {0,1}) if (pads[i]!=UINT32_MAX) assign(i,UINT32_MAX);
  }
  REXLOG_INFO("[debug-reset] borrowed pads blue={} red={} tick={}",int32_t(pads[0]),int32_t(pads[1]),f.tick);
}

// Called on the referee thread so the game can release both sides of a grapple together.
bool DebugReset(uint32_t manager, uint8_t* base, PPCContext* timer) {
  if (!Enabled() || !bound || ufc3_direct::spec.practice) return false;
  return provider.VisitAi([&](const auto&) {
    const auto callback = provider.DebugReset();
    if (!callback) return false;
    const auto f = SampleAi(base);
    const auto match = bound.load();
    if (f.phase != UFC3_LIVE || !f.tick || !f.fighters[0].cpu || !f.fighters[1].cpu ||
        !match || aa::R32(base,0x83574A08) != match || ufc3_titles::GameMode(base) != ufc3_titles::kModeExhibition ||
        aa::R32(base,match+696) || aa::R32(base,match+700) || aa::R32(base,match+760) ||
        rex::cvar::GetFlagByName("ufc3_online_mode") == "true") return false;
    const auto op = callback(&f,UFC3_RESET_POLL);
    if (op == UFC3_RESET_NONE) return false;
    const auto blue = ufc3_direct::LiveCharacter(base,match,1), red = ufc3_direct::LiveCharacter(base,match,0);
    if (!blue || !red || blue == red) return false;
    const bool guard = f.linked && f.fighters[0].position == 202 && f.fighters[1].position == 202;
    if (!timer) {
      return op == UFC3_RESET_FOLLOW_GUARD && guard && !ufc3_rules::StandupsOff() &&
             guardRelease.generation == f.generation && guardRelease.match == match &&
             guardRelease.blue == blue && guardRelease.red == red;
    }
    if (op == UFC3_RESET_RELEASE) {
      const auto paired = [](int p) { return p >= 100 && p <= 253; };
      if (!f.linked || !paired(f.fighters[0].position) || !paired(f.fighters[1].position)) return false;
      if (!aa::R32(base,manager) || ufc3_rules::StandupsOff()) return false;
      // The stock timer consumes +48 as a one-shot break request. Let its normal
      // state machine classify the pair, animate the break and clear both links.
      const auto count = aa::R32(base,manager+56);
      const auto pending = aa::R32(base,manager+48);
      ufc3_quick::S32(base,manager+48,1);
      if (guard) guardRelease = {f.generation,match,manager,blue,red,true};
      timer->f1.f64 = 0;
      __imp__sub_82CE6650(*timer,base);
      guardRelease.issuing = false;
      if (aa::R32(base,manager+56) == count) {
        guardRelease = {};
        ufc3_quick::S32(base,manager+48,pending);
        return false;
      }
      REXLOG_INFO("[debug-reset] release tick {} positions {} {}",f.tick,f.fighters[0].position,f.fighters[1].position);
      callback(&f,UFC3_RESET_RELEASED);
      return true;
    }
    const bool placeNow = op == UFC3_RESET_CENTER || op == UFC3_RESET_CORNERS;
    const auto standing = [placeNow](int p) { return unsigned(p)<=1 || (placeNow && p==51); };
    if (f.linked || !standing(f.fighters[0].position) || !standing(f.fighters[1].position)) return false;
    const bool corners = op == UFC3_RESET_CORNERS || op == UFC3_RESET_CHECK_CORNERS;
    const bool pride = ufc3_direct::spec.pride;
    const float x = pride ? (corners ? -250.f : -90.f) : (corners ? 350.f : 90.f);
    const float z = pride && corners ? -250.f : 0.f;
    if (op == UFC3_RESET_CHECK_CENTER || op == UFC3_RESET_CHECK_CORNERS) {
      auto nearTarget = [&](uint32_t ch, float sign) {
        return std::abs(ufc3_rules::LF(base,ch+80)-sign*x)<=5.f && std::abs(ufc3_rules::LF(base,ch+88)-sign*z)<=5.f;
      };
      const bool ok = nearTarget(blue,1) && nearTarget(red,-1);
      REXLOG_INFO("[debug-reset] verify tick {} pair ({},{}) ({},{}) ok {}",f.tick,ufc3_rules::LF(base,blue+80),
                  ufc3_rules::LF(base,blue+88),ufc3_rules::LF(base,red+80),ufc3_rules::LF(base,red+88),ok);
      callback(&f,ok ? UFC3_RESET_VERIFIED : UFC3_RESET_FAILED);
      return ok;
    }
    if (!placeNow) return false;
    auto place = [&](uint32_t ch, float sign) {
      ufc3_quick::S32(base,ch+80,std::bit_cast<uint32_t>(sign*x));
      ufc3_quick::S32(base,ch+88,std::bit_cast<uint32_t>(sign*z));
    };
    place(blue,1);
    place(red,-1);
    REXLOG_INFO("[debug-reset] place tick {} blue ({},{}) red ({},{})",f.tick,x,z,-x,-z);
    callback(&f,UFC3_RESET_PLACED);
    return true;
  });
}

void ClearInput(uint8_t* base, uint32_t brain, uint32_t buttons, uint32_t axes) {
  if (!Enabled() || !bound || !aa::Ptr(brain)) return;
  auto ai = aa::R32(base, brain + 1984);
  if (!aa::Ptr(ai)) return;
  int corner = aa::CornerOfAi(base, ai);
  auto refresh = [&] {
    if (aa::R32(base, brain + 1984) != ai || aa::CornerOfAi(base, ai) != corner)
      return Ufc3FrameV1{};
    return SampleAi(base);
  };
  const auto frame = SampleAi(base);
  const int id = aa::FidOfAi(base, ai);
  auto write = [&](uint32_t mask, int16_t x, int16_t y, Ufc3RightStickV1 right = {}) {
    REX_STORE_U32(buttons, mask);
    std::memset(base + axes, 0, 72);
    if (x) REX_STORE_U16(axes + 48, uint16_t(x));
    if (y) REX_STORE_U16(axes + 50, uint16_t(y));
    if (right.x) REX_STORE_U16(axes + 52, uint16_t(right.x));
    if (right.y) REX_STORE_U16(axes + 54, uint16_t(right.y));
  };
  auto hands = [&](unsigned side,Ufc3HandsV1& pose) {
#if defined(SVR_NATIVE_RENDERER)
    using namespace bd::gpu;
    static FootActor actors[2]{};
    auto& actor=actors[side];
    auto match=bound.load();
    auto ch=match ? ufc3_direct::LiveCharacter(base,match,corner) : 0;
    if (!ch || ch!=ai) return false;
    if ((actor.instance!=ch || actor.id!=uint32_t(id)) && !BindActor(base,ch,id,actor)) return false;
    constexpr unsigned left=std::size(anchors)-2;
    static_assert(anchors[left].name=="Bip L Hand" && anchors[left+1].name=="Bip R Hand");
    return JointPosition(actor,left,pose.left) && JointPosition(actor,left+1,pose.right);
#else
    return false;
#endif
  };
  if (!ApplyInput(frame,corner,id,ufc3_rules::LF(base,brain+11964),write,refresh,hands) &&
      Neutral(frame,corner,id,refresh)) write(0,0,0);
}

#ifdef UFC3_VERIFY_V3_READS
inline SampleData Decode(uint8_t*);
#endif
void Frame(PPCContext& ctx, uint8_t* base) {
  if (!Enabled() || !bound) return;
  provider.VisitAi([&](const auto& api) {
    SampledFighters sampled;
    auto f = SampleAi(base, &sampled);
    // A transient missing sample also has phase zero. Only a real result ends the binding.
    if (f.phase == UFC3_ENDED) {
      if (sampled.transient) return true;
      bound = 0;
    }
    if (f.phase != UFC3_LIVE) {
      api.on_frame(&f);
      DebugControllers(ctx,base,f,sampled.match);
      return true;
    }
    const auto match=sampled.match;
    auto current=[&] {
      return match && bound==match && generation==f.generation &&
             aa::R32(base,0x83574A08)==match;
    };
    ReadScope scope(ufc3_direct::kLiveCharacterBytes, [&](int side) {
      const auto ch = sampled.address[side];
      return current() && ufc3_rules::YcChar(base, match, 1-side) == ch ? ch : 0u;
    }, [&](uint32_t a, bool covered) -> const uint8_t* {
      if (!current() || a<0x10000 || !ufc3_quick::GuestPagesReadable(a,4)) return nullptr;
      auto p=base+a;
      // LiveCharacter checked this region for this callback. Keep the guest page check above.
      if (covered) return p;
      MEMORY_BASIC_INFORMATION mi{};
      if (!VirtualQuery(p,&mi,sizeof mi) || mi.State!=MEM_COMMIT ||
          (mi.Protect & (PAGE_GUARD|PAGE_NOACCESS)) ||
          static_cast<uint8_t*>(mi.BaseAddress)+mi.RegionSize < p+4) return nullptr;
      return p;
    });
#ifdef UFC3_VERIFY_V3_READS
    if (REXCVAR_GET(ufc3_pad_trace)) {
      auto reference=Decode(base);
      for (int side : {0,1}) {
        const auto& st=reference.stats[1-side];
        REXLOG_INFO("[v3ref] {} {} {} {} {}",f.generation,f.tick,side,st.stamina,st.cap);
      }
    }
#endif
    api.on_frame(&f);
    DebugControllers(ctx,base,f,match);
    const bool allowed = current() && f.tick > 0 && f.fighters[0].cpu && f.fighters[1].cpu &&
        !ufc3_direct::spec.practice && ufc3_titles::GameMode(base) == ufc3_titles::kModeExhibition &&
        !aa::R32(base,match+696) && !aa::R32(base,match+700) && !aa::R32(base,match+760);
    if (provider.Rematch(f.generation,allowed) && rex::cvar::GetFlagByName("ufc3_online_mode") != "true") {
      // Same selection as sub_82CE8B40 at 82CE9758. The game owns teardown and setup.
      constexpr uint32_t result = 0x83541EAC;
      base[result+22] = 1;
      ufc3_quick::S16(base,result+14,0xFFFF);
      base[result+16] = 0xFF;
      ufc3_quick::S32(base,match+696,1);
      REXLOG_INFO("[direct] rematch requested {} tick {}", f.generation, f.tick);
    }
    return true;
  });
}

bool Poll(uint8_t* base, double selector, int& result) {
  if (!Enabled() || !bound) return false;
  auto ai = aa::Ai(base);
  if (!ai) return false;
  int corner = aa::CornerOfAi(base, ai);
  int script = aa::Script(base);
  const int fighter=aa::FidOfAi(base, ai);
  const bool sent=Dispatch(SampleAi(base), corner, fighter, script, selector, result, [&] {
    if (aa::Ai(base) != ai || aa::CornerOfAi(base, ai) != corner || aa::Script(base) != script)
      return Ufc3FrameV1{};
    return SampleAi(base);
  });
  if (sent && selector==6300 && REXCVAR_GET(ufc3_ai_act_trace))
    REXLOG_INFO("[v3raw] {} {} {}",fighter,script,result);
  return sent;
}
}  // namespace ufc3_mod
#include "mod_hooks.h"
#if defined(SVR_NATIVE_RENDERER)
#include "native/ufc_foot_hooks.h"
#endif

REX_DEFINE_APP(ufc3, Ufc3App::Create)
