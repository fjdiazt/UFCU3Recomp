#include <ufc3/mod_api.h>

#include <windows.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>

static std::atomic<bool> stopping;
static std::atomic<uint64_t> first, last;
static std::atomic<int> ids[2];
static std::thread worker;
static int shutdowns;
static int commits;
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_input_v1(const Ufc3FrameV1*, uint32_t side, Ufc3CpuInputV1* input) {
  if (side == 1) input->buttons = 2048;
  else input->leftX = -32767;
  return 1;
}
#ifdef PROBE_V2
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_rematch_v1(uint64_t generation, int32_t allowed) {
  return generation == 7 && allowed;
}
static int applied;
static Ufc3ReadsV1 reader{};
extern "C" __declspec(dllexport) void __cdecl ufc3_mod_reads_v1(const Ufc3ReadsV1* r) {
  if (r && r->size >= sizeof reader && r->version == 1) reader=*r;
}
extern "C" __declspec(dllexport) int __cdecl CanRead() {
  uint32_t word=1;
  return reader.read_u32 ? reader.read_u32(0,0,&word) : -1;
}
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_hands_v1(const Ufc3FrameV1* f,uint32_t side,
    int32_t facing,const Ufc3HandsV1* p) {
  return f->generation==7 && side==1 && facing==-1 && p && p->left[0]==-12 && p->right[2]==88;
}
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_positions_v1(const Ufc3FrameV1* f,const Ufc3PositionsV1* p) {
  return f->generation==7 && p->pride && p->x[0]==-250 && p->z[1]==249;
}
extern "C" __declspec(dllexport) int __cdecl Applied() { return applied; }
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_right_stick_v1(const Ufc3FrameV1*, uint32_t side, Ufc3RightStickV1* out) {
  if (!side) out->y=-32767;
  return 1;
}
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_input_v2(const Ufc3FrameV1*, uint32_t side, Ufc3CpuInputV2* out) {
  if (!side) *out = {2048,-12000,30000};
  return 1;
}
extern "C" __declspec(dllexport) void __cdecl ufc3_mod_input_applied_v2(const Ufc3FrameV1*, uint32_t, const Ufc3CpuInputV2*) {
  ++applied;
}
#endif
static void __cdecl Commit() { ++commits; }
extern "C" __declspec(dllexport) int __cdecl Commits() { return commits; }
static void __cdecl Frame(const Ufc3FrameV1* frame) {
  if (frame->phase != UFC3_LIVE) return;
  if (!first) first = frame->tick;
  last = frame->tick;
}
static bool pending;
static int32_t raw;
extern "C" __declspec(dllexport) void __cdecl Offer(int32_t value) { raw=value; pending=true; }
static int32_t __cdecl Poll(const Ufc3FrameV1* frame, uint32_t side, int32_t script, int32_t selector, int32_t* value) {
  if (side < 2 && frame->fighters[side].cpu && script == 0)
    ids[side] = frame->fighters[side].id;
  if (selector==6300 && pending && side==0) { pending=false; *value=raw; return 1; }
  if (selector != -99) return 0;
  *value = 42;
  return 1;
}
static int32_t __cdecl Neutral(const Ufc3FrameV1*, uint32_t side) {
  return first ? 0 : side == 1;
}
static void __cdecl Shutdown() {
  stopping = true;
  worker.join();
  if (first) std::ofstream("probe-closed.txt") << shutdowns + 1;
  ++shutdowns;
}
extern "C" __declspec(dllexport) int __cdecl Calls() { return shutdowns; }
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_init_v2(uint32_t v, Ufc3ModV2* out) {
  if (v != 2 || !out || out->size != sizeof(*out)) return 0;
  stopping = false;
  worker = std::thread([] {
    while (!stopping) {
      if (ids[0] && ids[1] && first && last > first) {
        std::ofstream("probe.txt") << first << ' ' << last << ' ' << ids[0] << ' ' << ids[1];
        return;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
  *out = {sizeof(*out), 2, Shutdown, Frame, Poll, Commit, Neutral};
  if (GetEnvironmentVariableW(L"UFC3_PROBE_BAD_TABLE", nullptr, 0)) out->commit_poll = nullptr;
  return 1;
}
