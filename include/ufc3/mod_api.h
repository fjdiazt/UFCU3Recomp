#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Ufc3FrameV1 Ufc3FrameV1;

typedef struct Ufc3ModV1 {
  uint32_t size, version;
  void (__cdecl *on_frame)(const Ufc3FrameV1*);
  int32_t (__cdecl *on_poll)(const Ufc3FrameV1*, uint32_t side, int32_t script,
                             int32_t selector, int32_t* result);
  void (__cdecl *shutdown)(void);
} Ufc3ModV1;

typedef int32_t (__cdecl *Ufc3InitV1)(uint32_t host_version, Ufc3ModV1* out);

// Borrowed for the duration of a callback. No exceptions across the boundary.
typedef struct Ufc3StatsV1 {
  float stamina, cap;
  int32_t current[7], maximum[7];
} Ufc3StatsV1;

typedef struct Ufc3FightV1 {
  uint32_t generation, live; // zero generation means unavailable
  Ufc3StatsV1 corner[2]; // P1 blue, P2 red
} Ufc3FightV1;

typedef struct Ufc3UiV1 {
  int32_t (__cdecl *section)(const char* label);
  void (__cdecl *heading)(const char* left, const char* right);
  // Column 2 spans both roles. Negative checked values request disabled controls.
  int32_t (__cdecl *toggle)(uint32_t column, const char* label, int32_t checked);
} Ufc3UiV1;

typedef struct Ufc3ControlsV1 {
  uint32_t size, version;
  void (__cdecl *draw)(const Ufc3UiV1*, const Ufc3FightV1*);
  // 0 current stamina, 1..7 zone health, 8 stamina ceiling. Only 1 requests protection.
  int32_t (__cdecl *block_loss)(uint32_t generation, uint32_t role, uint32_t resource);
  void (__cdecl *shutdown)();
  double (__cdecl *round_elapsed)(uint32_t generation, uint32_t round, double elapsed_ticks);
  int32_t (__cdecl *hold_submission)(uint32_t generation);
} Ufc3ControlsV1;

#ifdef __cplusplus
}
#endif
