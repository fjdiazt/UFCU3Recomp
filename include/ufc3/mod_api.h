#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { UFC3_ENDED, UFC3_LIVE, UFC3_PAUSED };
typedef struct Ufc3FighterV1 {
  int32_t id, position;
  uint32_t cpu;
} Ufc3FighterV1;

// Borrowed for one callback. Index 0 is P1 (blue), index 1 is P2 (red).
typedef struct Ufc3FrameV1 {
  uint64_t generation, tick;
  uint32_t phase, linked;
  Ufc3FighterV1 fighters[2];
} Ufc3FrameV1;

// Optional ufc3_mod_reads_v1. Only during live on_frame. -1 = guest VA, 0/1 = fighter offset.
typedef struct Ufc3ReadsV1 {
  uint32_t size, version;
  int32_t (__cdecl *read_u32)(int32_t side, uint32_t address_or_offset, uint32_t* out);
} Ufc3ReadsV1;
typedef void (__cdecl *Ufc3BindReadsV1)(const Ufc3ReadsV1*);

typedef struct Ufc3ModV2 {
  uint32_t size, version;
  // Fixed v2 prefix allows shutdown even if another callback fails validation.
  void (__cdecl *shutdown)(void);
  void (__cdecl *on_frame)(const Ufc3FrameV1*);
  // Only a validated reply receives commit_poll, synchronously before any
  // other callback. Discard any proposal that receives no commit.
  int32_t (__cdecl *on_poll)(const Ufc3FrameV1*, uint32_t side, int32_t script,
                             int32_t selector, int32_t* result);
  void (__cdecl *commit_poll)(void);
  // Return 1 to clear generated CPU input for this side. Cannot inject buttons or axes.
  int32_t (__cdecl *neutral)(const Ufc3FrameV1*, uint32_t side);
} Ufc3ModV2;

typedef int32_t (__cdecl *Ufc3InitV2)(uint32_t host_version, Ufc3ModV2* out);

// Optional AI export ufc3_mod_input_v1. Positive left X moves toward the opponent.
typedef struct Ufc3CpuInputV1 {
  uint32_t buttons;
  int16_t leftX;
} Ufc3CpuInputV1;
typedef int32_t (__cdecl *Ufc3InputV1)(const Ufc3FrameV1*, uint32_t side, Ufc3CpuInputV1* input);

// Optional AI exports. X is fighter-relative, Y is screen-relative.
// input_applied_v2 is synchronous and only follows a successful v2 write.
typedef struct Ufc3CpuInputV2 {
  uint32_t buttons;
  int16_t leftX, leftY;
} Ufc3CpuInputV2;
typedef int32_t (__cdecl *Ufc3InputV2)(const Ufc3FrameV1*, uint32_t, Ufc3CpuInputV2*);
typedef void (__cdecl *Ufc3AppliedV2)(const Ufc3FrameV1*, uint32_t, const Ufc3CpuInputV2*);
// Optional ufc3_mod_right_stick_v1 accompanies a v2 proposal. Both axes are screen-relative.
typedef struct Ufc3RightStickV1 { int16_t x, y; } Ufc3RightStickV1;
typedef int32_t (__cdecl *Ufc3RightStickFnV1)(const Ufc3FrameV1*, uint32_t, Ufc3RightStickV1*);
// Optional ufc3_mod_positions_v1. Borrowed world coordinates in frame order.
typedef struct Ufc3PositionsV1 {
  uint32_t pride;
  float x[2], z[2];
} Ufc3PositionsV1;
typedef int32_t (__cdecl *Ufc3PositionsFnV1)(const Ufc3FrameV1*, const Ufc3PositionsV1*);

// Optional ufc3_mod_hands_v1 before input. Borrowed hand joints, or null if unavailable.
// Facing is the sign of the stick direction toward the opponent, 0 if unknown.
typedef struct Ufc3HandsV1 { float left[3], right[3]; } Ufc3HandsV1;
typedef int32_t (__cdecl *Ufc3HandsFnV1)(const Ufc3FrameV1*, uint32_t side, int32_t facing, const Ufc3HandsV1*);

// Optional ufc3_mod_debug_reset_v1, serialized with AI callbacks in debug Exhibition.
// Only POLL accepts a command. Completion requires a later verified placement.
// CONTROL asks whether this explicit reset still needs temporary CPU ownership.
enum { UFC3_RESET_POLL, UFC3_RESET_RELEASED, UFC3_RESET_PLACED, UFC3_RESET_VERIFIED, UFC3_RESET_FAILED,
       UFC3_RESET_CONTROL };
enum { UFC3_RESET_NONE, UFC3_RESET_RELEASE, UFC3_RESET_CENTER, UFC3_RESET_CORNERS,
       UFC3_RESET_CHECK_CENTER, UFC3_RESET_CHECK_CORNERS, UFC3_RESET_FOLLOW_GUARD, UFC3_RESET_BORROW,
       UFC3_RESET_RETURN_BLUE, UFC3_RESET_RETURN_RED };
typedef int32_t (__cdecl *Ufc3DebugResetV1)(const Ufc3FrameV1*, int32_t event);

// round_v1(0,0) returns 1 to request multi-round sampling. Subsequent rounds start at 1.
enum { UFC3_ROUND_LIVE = 1, UFC3_ROUND_PAUSED, UFC3_ROUND_BREAK, UFC3_ROUND_FINISHED };
// Optional export polled after a live AI frame. Return 1 once to request an offline CPU rematch.
typedef int32_t (__cdecl *Ufc3RematchV1)(uint64_t generation, int32_t allowed);
typedef int32_t (__cdecl *Ufc3RoundV1)(uint32_t round, uint32_t phase);

// Borrowed for the duration of a callback. No exceptions across the boundary.
typedef struct Ufc3StatsV1 {
  float stamina, cap;
  int32_t current[7], maximum[7];
} Ufc3StatsV1;

typedef struct Ufc3FightV1 {
  uint32_t generation, live; // zero generation means unavailable
  Ufc3StatsV1 corner[2]; // P1 blue, P2 red
} Ufc3FightV1;

// Optional ufc3_mod_settings_v1 export on Controls plugins, called once before publication.
// Copy callbacks before returning. Read at bind, write on explicit UI edits only.
// Suffix [a-z][a-z0-9_]{0,63} is shared across providers. 1 succeeds, 0 fails.
typedef struct Ufc3SettingsV1 {
  uint32_t size, version;
  int32_t (__cdecl *read_u32)(const char* suffix, uint32_t* value);
  int32_t (__cdecl *write_u32)(const char* suffix, uint32_t value);
} Ufc3SettingsV1;
typedef void (__cdecl *Ufc3BindSettingsV1)(const Ufc3SettingsV1*);

typedef struct Ufc3UiV1 {
  int32_t (__cdecl *section)(const char* label);
  void (__cdecl *heading)(const char* left, const char* right);
  // Column 2 spans both roles. Negative checked values request disabled controls.
  int32_t (__cdecl *toggle)(uint32_t column, const char* label, int32_t checked);
} Ufc3UiV1;

// Legacy 1 freezes time and scoring, leaving the HUD visible.
enum { UFC3_SUB_TIME = 2, UFC3_SUB_PROTECT_P1 = 4, UFC3_SUB_PROTECT_P2 = 8, UFC3_SUB_HIDE_HUD = 16 };

enum {
  UFC3_SUB_OFF, UFC3_SUB_IDLE, UFC3_SUB_P1, UFC3_SUB_P2,
  UFC3_SUB_CANCEL, UFC3_SUB_FINISH, UFC3_SUB_ESCAPE, UFC3_SUB_REVERSE
};

typedef struct Ufc3ControlsV1 {
  uint32_t size, version;
  void (__cdecl *draw)(const Ufc3UiV1*, const Ufc3FightV1*);
  // 0 current stamina, 1..7 zone health, 8 stamina ceiling. Only 1 requests protection.
  int32_t (__cdecl *block_loss)(uint32_t generation, uint32_t role, uint32_t resource);
  void (__cdecl *shutdown)();
  double (__cdecl *round_elapsed)(uint32_t generation, uint32_t round, double elapsed_ticks);
  int32_t (__cdecl *hold_submission)(uint32_t generation);
  // Optional tail. Registers D-pad Down during live submissions on the first pad.
  // Return OFF to pass LB/RB and ABXY through, IDLE to capture them, or one action above.
  int32_t (__cdecl *submission_input)(uint32_t generation, uint32_t held, uint32_t pressed);
  // Return 1 to suspend the referee's ground inactivity timer. Clinches are unaffected.
  int32_t (__cdecl *prevent_standup)(uint32_t generation);
  // Return 1 to block an opponent transition. Defender 0 is blue, 1 is red.
  int32_t (__cdecl *block_transition)(uint32_t generation, uint32_t defender);
} Ufc3ControlsV1;

#ifdef __cplusplus
}
#endif
