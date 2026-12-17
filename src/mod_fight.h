#pragma once
#include "mod_loader.h"
#include <cmath>

namespace ufc3_mod {
struct SampleData {
  uint32_t match{}, fighter[2]{};
  int mode{}, phase{};
  float clock{};
  uint32_t round{};
  bool paused{}, ended{};
  Ufc3StatsV1 stats[2]{};
  uint32_t wheel{}; // Active submission root.
};

inline bool ValidStats(const Ufc3StatsV1& s) {
  if (!std::isfinite(s.stamina) || !std::isfinite(s.cap) ||
      s.cap <= 0 || s.stamina < 0 || s.stamina > s.cap) return false;
  for (int z = 0; z < 7; ++z)
    if (s.maximum[z] <= 0 || s.current[z] < 0 || s.current[z] > s.maximum[z]) return false;
  return true;
}

inline uint32_t Filter(uint32_t mask, uint32_t side, uint32_t resource, uint32_t generation,
                       decltype(Ufc3ControlsV1::block_loss) block) {
  if (!generation || !block || (side != 1 && side != 2) || resource > 8) return mask;
  return block(generation, side == 2 ? 0 : 1, resource) == 1 ? mask | side : mask;
}

inline uint32_t FilterAll(uint32_t mask, uint32_t side, uint32_t resource, uint32_t generation,
                          std::span<const Ufc3ControlsV1> controls) {
  for (const auto& api : controls)
    mask = Filter(mask, side, resource, generation, api.block_loss);
  return mask;
}

inline double Adjusted(double raw, double proposed) {
  return std::isfinite(proposed) && proposed >= 0 && proposed <= raw ? proposed : raw;
}

inline bool Unresolved(int32_t score, float remaining) {
  return score > -100 && score < 100 && std::isfinite(remaining) && remaining > 0;
}

struct SubmissionStep {
  int action{};
  float ticks{};
};

inline bool BothGrounded(int red, int blue) {
  return red >= 200 && red <= 253 && blue >= 200 && blue <= 253;
}

inline bool BlockTransition(uint32_t generation, unsigned attacker, int pos, int other,
                            std::span<const Ufc3ControlsV1> controls) {
  const bool clinch = pos >= 100 && pos < 200 && other >= 100 && other < 200;
  if (!generation || attacker > 1 || !(clinch || BothGrounded(pos,other))) return false;
  // Game index 0 attacks blue (role 0), index 1 attacks red (role 1).
  for (const auto& api : controls)
    if (api.block_transition && api.block_transition(generation,attacker) == 1) return true;
  return false;
}

class Fight {
  std::mutex guard_;
  Ufc3FightV1 frame_{};
  SampleData last_{};
  uint32_t serial_{};
  bool armed_{}, seen_live_{};
  bool prevent_standup_{};
  uint32_t submission_{};
  static constexpr uint16_t directorButtons = 0xf300, dpadDown = 0x0002;
  uint16_t buttons_{}, captured_{}, pressed_{}, captureMask_{};
  SubmissionStep step_{};
  int escape_{};
  double offset_{};

 public:
  void Begin() {
    std::lock_guard lock(guard_);
    ++serial_;
    armed_ = true;
    seen_live_ = false;
    frame_ = {};
    last_ = {};
    buttons_ = captured_ = pressed_ = captureMask_ = 0;
    step_ = {};
    escape_ = 0;
    offset_ = 0;
  }

  void Update(const SampleData& s, decltype(Ufc3ControlsV1::round_elapsed) elapsed = nullptr,
              decltype(Ufc3ControlsV1::hold_submission) hold = nullptr) {
    Ufc3ControlsV1 api{};
    api.round_elapsed = elapsed;
    api.hold_submission = hold;
    Update(s, std::span(&api, 1));
  }

  void Update(const SampleData& s, std::span<const Ufc3ControlsV1> controls) {
    std::lock_guard lock(guard_);
    if (!armed_) return;
    // Setup may still expose the previous fight's result before the first live tick.
    if (s.ended && !seen_live_) {
      last_ = {};
      frame_ = {};
      return;
    }
    const bool changed = last_.match && (s.match != last_.match ||
        s.fighter[0] != last_.fighter[0] || s.fighter[1] != last_.fighter[1]);
    if (changed || s.mode != 3 || s.ended || !s.match || !s.fighter[0] ||
        !s.fighter[1] || s.fighter[0] == s.fighter[1] || !std::isfinite(s.clock)) {
      if (last_.match) armed_ = false;
      frame_ = {};
      return;
    }
    const bool live = last_.match && s.phase == -1 && !s.paused && s.round == last_.round &&
                      s.clock > last_.clock && last_.clock >= 0;
    if (live) seen_live_ = true;
    if (s.round != last_.round) offset_ = 0;
    const bool continuing = live && frame_.live && s.wheel && s.wheel == last_.wheel;
    const auto ticks = continuing ? s.clock - last_.clock : 0.f;
    last_ = s;
    step_ = {};
    if (!continuing) {
      captured_ = pressed_ = 0;
      escape_ = 0;
    }
    // A transient invalid fighter reading must not advance the bell to raw time.
    if (live) {
      double elapsed = s.clock;
      for (const auto& api : controls) {
        if (!api.round_elapsed) continue;
        double proposal = Adjusted(s.clock, api.round_elapsed(serial_, s.round, s.clock));
        if (proposal < elapsed) elapsed = proposal;
      }
      offset_ = s.clock - elapsed;
    }
    if (!ValidStats(s.stats[0]) || !ValidStats(s.stats[1])) {
      frame_ = {};
      return;
    }
    frame_ = {serial_, live, {s.stats[1], s.stats[0]}};
    prevent_standup_ = false;
    submission_ = 0;
    captureMask_ = 0;
    if (live) {
      constexpr uint32_t all = UFC3_SUB_TIME | UFC3_SUB_PROTECT_P1 | UFC3_SUB_PROTECT_P2;
      for (const auto& api : controls) {
        if (api.prevent_standup && api.prevent_standup(serial_) == 1) prevent_standup_ = true;
        if (s.wheel && api.submission_input && !step_.action) {
          captureMask_ = dpadDown;
          const auto action = api.submission_input(serial_, captured_, pressed_);
          if (action >= UFC3_SUB_IDLE && action <= UFC3_SUB_REVERSE) step_ = {action, ticks};
        }
        if (!api.hold_submission) continue;
        const uint32_t flags = api.hold_submission(serial_);
        if (flags == 1) submission_ |= all;
        else if (!(flags & ~(all | UFC3_SUB_HIDE_HUD))) submission_ |= flags;
      }
      if (step_.action > UFC3_SUB_IDLE) submission_ |= UFC3_SUB_PROTECT_P1 | UFC3_SUB_PROTECT_P2;
    }
    if (step_.action) captureMask_ |= directorButtons;
    captured_ &= captureMask_;
    pressed_ = 0;
  }

  bool PreventStandup(uint32_t match) {
    std::lock_guard lock(guard_);
    return frame_.live && last_.match == match && prevent_standup_;
  }

  bool HideSubmissionHud() {
    std::lock_guard lock(guard_);
    return frame_.live && last_.wheel && (submission_ & UFC3_SUB_HIDE_HUD);
  }

  void ClearMenuInput() {
    std::lock_guard lock(guard_);
    // A/B held while closing Settings must be released before they can resolve a submission.
    buttons_ = directorButtons | dpadDown;
    captured_ = pressed_ = captureMask_ = 0;
    step_ = {};
  }

  uint16_t Pad(uint16_t buttons) {
    std::lock_guard lock(guard_);
    const auto down = buttons & ~buttons_ & captureMask_;
    buttons_ = buttons;
    if (!frame_.live || !captureMask_) return buttons;
    // Never turn a button held entering the wheel into an immediate finish.
    pressed_ |= down;
    captured_ = (captured_ & buttons) | down;
    return buttons & ~captureMask_;
  }

  SubmissionStep TakeStep(uint32_t root, uint32_t generation) {
    std::lock_guard lock(guard_);
    if (!frame_.live || generation != serial_ || last_.wheel != root || step_.action <= UFC3_SUB_IDLE) return {};
    const auto result = step_;
    step_.action = UFC3_SUB_IDLE;
    if (result.action == UFC3_SUB_ESCAPE || result.action == UFC3_SUB_REVERSE) escape_ = result.action;
    return result;
  }

  int Escape(uint32_t root, uint32_t generation) {
    std::lock_guard lock(guard_);
    return frame_.live && generation == serial_ && root == last_.wheel ? escape_ : 0;
  }

  Ufc3FightV1 Snapshot() {
    std::lock_guard lock(guard_);
    return frame_;
  }

  double Clock(uint32_t match, uint32_t round, double raw) {
    std::lock_guard lock(guard_);
    if (!armed_ || last_.match != match || last_.round != round || !offset_) return raw;
    return raw > offset_ ? raw - offset_ : 0;
  }

  uint32_t Holding(uint32_t scorer = 0) {
    std::lock_guard lock(guard_);
    if (!frame_.live || !submission_) return 0;
    // Red scores against P1 blue. Blue scores against P2 red.
    const auto flag = !scorer ? UFC3_SUB_TIME :
                      scorer == last_.fighter[0] ? UFC3_SUB_PROTECT_P1 :
                      scorer == last_.fighter[1] ? UFC3_SUB_PROTECT_P2 : 0;
    return (submission_ & flag) ? frame_.generation : 0;
  }

  uint32_t Eligible(uint32_t match, uint32_t fighter, uint32_t side) {
    std::lock_guard lock(guard_);
    return frame_.live && match == last_.match && (side == 1 || side == 2) &&
           fighter == last_.fighter[side-1] ? frame_.generation : 0;
  }
};

void Sample(uint8_t* base);
inline Fight fight;
inline Ufc3FightV1 Snapshot() { return fight.Snapshot(); }
inline void BeginMatch() { if (provider.Ready()) fight.Begin(); }
} // namespace ufc3_mod
