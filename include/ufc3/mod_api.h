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

typedef struct Ufc3ModV1 {
  uint32_t size, version;
  void (__cdecl *on_frame)(const Ufc3FrameV1*);
  int32_t (__cdecl *on_poll)(const Ufc3FrameV1*, uint32_t side, int32_t script,
                             int32_t selector, int32_t* result);
  // Return 1 to clear generated CPU input for this side. Cannot inject buttons or axes.
  int32_t (__cdecl *neutral)(const Ufc3FrameV1*, uint32_t side);
  void (__cdecl *shutdown)(void);
} Ufc3ModV1;

typedef int32_t (__cdecl *Ufc3InitV1)(uint32_t host_version, Ufc3ModV1* out);
#ifdef __cplusplus
}
#endif
