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
#ifdef __cplusplus
}
#endif
