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
#ifdef __cplusplus
}
#endif
