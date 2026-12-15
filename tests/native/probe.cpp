#include <ufc3/mod_api.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>

static std::atomic<bool> stopping;
static std::atomic<uint64_t> first, last;
static std::atomic<int> ids[2];
static std::thread worker;
static int shutdowns;
static void __cdecl Frame(const Ufc3FrameV1* frame) {
  if (frame->phase != UFC3_LIVE) return;
  if (!first) first = frame->tick;
  last = frame->tick;
}
static int32_t __cdecl Poll(const Ufc3FrameV1* frame, uint32_t side, int32_t script, int32_t selector, int32_t* value) {
  if (side < 2 && frame->fighters[side].cpu && script == 0)
    ids[side] = frame->fighters[side].id;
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
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_init_v1(uint32_t v, Ufc3ModV1* out) {
  if (v != 1 || !out || out->size < sizeof(*out)) return 0;
  worker = std::thread([] {
    while (!stopping) {
      if (ids[0] && ids[1] && first && last > first) {
        std::ofstream("probe.txt") << first << ' ' << last << ' ' << ids[0] << ' ' << ids[1];
        return;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
  *out = {sizeof(*out), 1, Frame, Poll, Neutral, Shutdown};
  return 1;
}
