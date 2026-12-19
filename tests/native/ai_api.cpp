#include "mod_loader.h"
#include <cassert>
#include <cmath>

using namespace ufc3_mod;
static void test_round_clock() {
  RoundClock clock{};
  assert(clock.update(7,1,200,UFC3_ROUND_LIVE) == 200);
  assert(clock.update(7,1,201,UFC3_ROUND_BREAK) == 200);
  assert(clock.update(7,2,0,UFC3_ROUND_LIVE) == 200);
  assert(clock.update(7,2,1,UFC3_ROUND_LIVE) == 201);
  assert(clock.update(7,2,2,UFC3_ROUND_PAUSED) == 201);
  assert(!clock.update(7,2,0,UFC3_ROUND_LIVE));
  assert(!clock.update(7,4,0,UFC3_ROUND_LIVE));
  assert(!clock.rematch(7,2,0,UFC3_ROUND_LIVE));
  assert(clock.rematch(7,1,0,UFC3_ROUND_LIVE));
  RoundClock first{7,337,337,1,UFC3_ROUND_LIVE};
  assert(first.rematch(7,1,0,UFC3_ROUND_LIVE));
  assert(!first.rematch(7,1,336,UFC3_ROUND_LIVE));
  assert(!first.rematch(7,1,0,UFC3_ROUND_PAUSED));
  assert(!first.rematch(8,1,0,UFC3_ROUND_LIVE));
}

static void test_applied(HMODULE ref, Ufc3FrameV1 frame) {
  auto count = reinterpret_cast<int(__cdecl*)()>(GetProcAddress(ref, "Applied"));
  Ufc3PositionsV1 positions{1,{-250.f,250.f},{-249.f,249.f}};
  Ufc3HandsV1 pose{{-12,150,0},{5,126,88}};
  assert(provider.VisitAi([&](const auto&){
    return provider.Hands(frame,1,-1,&pose)==bool(count) && !provider.Hands(frame,1,0,&pose);
  }));
  assert(provider.VisitAi([&](const auto&){
    return provider.Positions(frame,positions)==bool(count);
  }));
  Ufc3CpuInputV2 out{};
  auto write = [&](uint32_t b,int16_t x,int16_t y,Ufc3RightStickV1 right) {
    assert(right.x==0 && right.y==(count ? -32767 : 0));
    if (count) assert(count() == 0);
    out = {b,x,y};
  };
  auto lost = frame;
  lost.fighters[1].cpu = 0;
  assert(!ApplyInput(frame,0,301,1.f,write,[&]{return lost;}));
  assert(!ApplyInput(frame,1,303,0.f,write,[&]{return frame;}));
  if (count) assert(count() == 0);
  assert(ApplyInput(frame,1,303,1.f,write,[&]{return frame;}));
  if (count) {
    assert(count() == 1 && out.leftX == -12000 && out.leftY == 30000 && out.buttons == 2048);
    auto save = [&](uint32_t b,int16_t x,int16_t y,Ufc3RightStickV1 right){
      assert(!right.x && !right.y);
      out = {b,x,y};
    };
    assert(ApplyInput(frame,0,301,1.f,save,[&]{return frame;}));
    assert(count()==2 && !out.buttons && !out.leftX && !out.leftY);
  } else assert(out.leftX == -32767 && !out.leftY);
}
int wmain(int argc, wchar_t** argv) {
  test_round_clock();
  assert(GeneratorInput(0x82BC130C, 1000, 1080, 1112));
  assert(!GeneratorInput(0x82BC12EC, 1000, 1080, 1112));
  assert(!GeneratorInput(0x82BC130C, 1000, 1084, 1112));
  assert(!GeneratorInput(0x82BC130C, 1000, 1080, 1116));
  assert(argc == 2);
  assert(ParsePaths(GetCommandLineW()) == Paths{} && !Enabled());
  assert(!GetModuleHandleW(argv[1]));
  assert(!Enabled());
  assert(!provider.Load(L"probe.dll") && !provider.Load(L"C:\\missing\\no.dll"));
  wchar_t system[MAX_PATH];
  GetSystemDirectoryW(system, MAX_PATH);
  assert(!provider.Load(std::filesystem::path(system) / L"version.dll"));
  assert(!GetModuleHandleW(argv[1]));
  auto ref = LoadLibraryW(argv[1]);
  auto calls = reinterpret_cast<int(__cdecl*)()>(GetProcAddress(ref, "Calls"));
  assert(calls && !calls());
  auto commits = reinterpret_cast<int(__cdecl*)()>(GetProcAddress(ref, "Commits"));
  assert(!Valid({}));
  SetEnvironmentVariableW(L"UFC3_PROBE_BAD_TABLE", L"1");
  assert(!provider.Load(argv[1]) && !Enabled() && calls() == 1);
  SetEnvironmentVariableW(L"UFC3_PROBE_BAD_TABLE", nullptr);
  assert(provider.Load(argv[1]) && Enabled());
  Ufc3ModV2 api{};
  assert(provider.VisitAi([&](const auto& table) { api = table; return true; }));
  auto bad = api;
  bad.neutral = nullptr;
  assert(!Valid(bad));
  bad = api;
  bad.version++;
  assert(!Valid(bad));
  bad = api;
  bad.size--;
  assert(!Valid(bad));
  bad = api;
  bad.on_poll = nullptr;
  assert(!Valid(bad));
  Ufc3FrameV1 frame{7, 10, UFC3_LIVE, 0, {{303, 0, 1}, {301, 1, 1}}};
  test_applied(ref,frame);
  auto read = reinterpret_cast<int(__cdecl*)()>(GetProcAddress(ref, "CanRead"));
  assert(bool(read)==bool(GetProcAddress(ref,"Applied")));
  assert(!provider.Rematch(7,false));
  assert(provider.Rematch(7,true)==bool(read));
  assert(!provider.Rematch(8,true));
  if (read) {
    assert(!read());
    {
      ReadScope scope(0, [](int){return 1u;},[](uint32_t, bool){return reinterpret_cast<const uint8_t*>("word");});
      assert(read()==1);
    }
    assert(!read());
  }
  int result = 17;
  auto poll = [&](int corner, int id, double selector, Ufc3FrameV1 after) {
    return Dispatch(frame, corner, id, 0, selector, result, [&] { return after; });
  };
  assert(Side(1) == 0 && Side(0) == 1);
  Ufc3CpuInputV1 mask{77, 0};
  auto current = [&] { return frame; };
  assert(Input(frame, 0, 301, mask, current) && mask.buttons == 2048);
  assert(Input(frame, 1, 303, mask, current) && mask.leftX == -32767);
  assert(StickX(mask, 1.f) == -32767 && StickX(mask, -1.f) == 32767);
  assert(!StickX(mask, 0.f).has_value() && !StickX({4096, 32767}, NAN).has_value());
  assert(StickX({2048, 0}, NAN) == 0);
  auto lost = frame;
  lost.fighters[1].cpu = 0;
  assert(!Input(frame, 0, 301, mask, [&] { return lost; }) && mask.leftX == -32767);
  lost = frame;
  lost.generation++;
  assert(!Input(frame, 0, 301, mask, [&] { return lost; }) && mask.leftX == -32767);
  assert(!poll(-1, 303, -99, frame) && !poll(0, 303, -99, frame));
  assert(!poll(0, 301, 12, frame) && result == 17);
  for (auto id : {NAN, INFINITY, -INFINITY, 1e20f, -99.5f})
    assert(!poll(0, 301, id, frame));
  auto changed = frame;
  changed.tick++;
  assert(!poll(0, 301, -99, changed) && result == 17 && commits() == 0);
  changed = frame;
  changed.fighters[1].cpu = 0;
  assert(!poll(0, 301, -99, changed) && result == 17);
  assert(!Neutral(frame, 0, 301, [&] { return changed; }));
  assert(!Neutral(frame, 1, 303, [&] { return frame; }));
  assert(Neutral(frame, 0, 301, [&] { return frame; }));
  changed = frame;
  changed.generation++;
  assert(!poll(0, 301, -99, changed));
  changed = frame;
  changed.linked = 1;
  assert(!poll(0, 301, -99, changed));
  for (auto phase : {UFC3_PAUSED, UFC3_ENDED}) {
    frame.phase = phase;
    assert(!poll(0, 301, -99, frame));
  }
  frame.phase = UFC3_LIVE;
  assert(poll(1, 303, -99, frame) && result == 42);
  assert(poll(0, 301, -99, frame));
  assert(commits() == 2);
  auto offer=reinterpret_cast<void(__cdecl*)(int32_t)>(GetProcAddress(ref,"Offer"));
  auto query=[&](int corner,const Ufc3FrameV1& next) {
    bool sent=poll(corner, corner ? 303 : 301, 6300,next);
    return PollValue(6300,sent,result);
  };
  for (int value : {0,INT32_MIN,INT32_MAX,-1}) {
    offer(value);
    assert(query(0,frame)==0.5 && query(1,frame)==double(value) && query(1,frame)==0.5);
  }
  offer(0);
  assert(query(1,lost)==0.5 && query(1,frame)==0.5 && commits()==6);
  assert(PollValue(6301,false,1)==0);
  provider.Stop();
  assert(!poll(1, 303, -99, frame));
  provider.Stop();
  assert(calls() == 2 && !Enabled());
  FreeLibrary(ref);
  assert(!GetModuleHandleW(argv[1]));
  assert(!Input(frame, 0, 301, mask, current) && mask.leftX == -32767);
  assert(provider.Load(std::filesystem::path(argv[1]).parent_path() / "ai.dll"));
  assert(!Input(frame, 0, 301, mask, current) && mask.leftX == -32767);
  provider.Stop();
}
