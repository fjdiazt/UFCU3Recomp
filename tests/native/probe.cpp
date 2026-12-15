#include <ufc3/mod_api.h>
#include <windows.h>
#include <atomic>

static std::atomic<int>* stops;
static int bits[2]{};
static void Stop() { ++*stops; }
extern "C" __declspec(dllexport) void Track(std::atomic<int>* value) { stops = value; }
#ifdef PROBE_AI
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_init_v1(uint32_t, Ufc3ModV1* out) {
  *out = {sizeof(*out), 1, [](const Ufc3FrameV1*){},
    [](const Ufc3FrameV1*, uint32_t, int32_t, int32_t, int32_t*) { return 0; }, []{}};
  return 1;
}
#else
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
