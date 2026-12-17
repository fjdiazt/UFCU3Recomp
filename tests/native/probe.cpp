#include <ufc3/mod_api.h>
#include <windows.h>
#include <atomic>

static std::atomic<int>* stops;
static std::atomic<int>* ai_stops;
static int bits[2]{};
#ifdef PROBE_SETTINGS
extern "C" __declspec(dllexport) void __cdecl ufc3_mod_settings_v1(const Ufc3SettingsV1* settings) {
  uint32_t v{};
  if (settings->read_u32("probe_v1",&v)) bits[0]=v;
}
#endif
static void (*observe)(int);
static int tag;
extern "C" __declspec(dllexport) void ObserveStop(void (*notify)(int), int id) {
  observe = notify;
  tag = id;
}
static void Stop() {
  if (stops) ++*stops;
  if (observe) observe(tag);
}
extern "C" __declspec(dllexport) void Track(std::atomic<int>* value, std::atomic<int>* ai) {
  stops = value;
  ai_stops = ai;
}
#if defined(PROBE_AI) || defined(PROBE_BOTH)
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_init_v2(uint32_t v, Ufc3ModV2* out) {
  if (v != 2 || out->size != sizeof(*out)) return 0;
  *out = {sizeof(*out), 2, []{ if (ai_stops) ++*ai_stops; },
    [](const Ufc3FrameV1*){},
    [](const Ufc3FrameV1*, uint32_t, int32_t, int32_t, int32_t*) { return 0; },
    []{}, [](const Ufc3FrameV1*, uint32_t) { return 0; }};
  char mode[16]{};
  GetEnvironmentVariableA("UFC3_PROBE", mode, sizeof(mode));
  if (*mode == 'a') out->on_poll = nullptr;
  return 1;
}
#endif
#ifndef PROBE_AI
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_controls_v1(uint32_t version, Ufc3ControlsV1* out) {
  if (version != 1 || out->size < sizeof(*out)) return 0;
  *out = {sizeof(*out), 1,
    [](const Ufc3UiV1* ui, const Ufc3FightV1* f) {
      if (ui->section("probe") && f && f->generation==41 && f->corner[0].stamina==10 && f->corner[1].stamina==15)
        for (int i=0; i<2; ++i) bits[i]=ui->toggle(i,"test",0);
    },
    [](uint32_t, uint32_t role, uint32_t) { return bits[role]; }, Stop};
  char mode[8]{};
  GetEnvironmentVariableA("UFC3_PROBE", mode, sizeof(mode));
  if (*mode == 's') out->size = 4;
  if (*mode == 'v') out->version = 3;
  if (*mode == 'n') out->draw = nullptr;
  return *mode != 'r';
}
#endif
