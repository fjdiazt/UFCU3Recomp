#include <ufc3/mod_api.h>

static int shutdowns;
static void __cdecl Frame(const Ufc3FrameV1*) {}
static int32_t __cdecl Poll(const Ufc3FrameV1*, uint32_t, int32_t, int32_t selector, int32_t* value) {
  if (selector != -99) return 0;
  *value = 42;
  return 1;
}
static void __cdecl Shutdown() { ++shutdowns; }
extern "C" __declspec(dllexport) int __cdecl Calls() { return shutdowns; }
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_init_v1(uint32_t v, Ufc3ModV1* out) {
  if (v != 1 || !out || out->size < sizeof(*out)) return 0;
  *out = {sizeof(*out), 1, Frame, Poll, Shutdown};
  return 1;
}
