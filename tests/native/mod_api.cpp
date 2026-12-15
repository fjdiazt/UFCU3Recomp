#include "mod_loader.h"
#include <cassert>
#include <thread>
#include <cstdio>

std::atomic<bool> entered, release;
int main(int argc, char** argv) {
  assert(argc == 2);
  ufc3_mod::Loader host;
  std::filesystem::path path(argv[1]);
  assert(host.Load({}) && !host.Ready() && !GetModuleHandleW(path.c_str()));
  static int clicks = 0;
  Ufc3FightV1 frame{41,1,{{10,20},{15,20}}};
  Ufc3UiV1 fake{[](const char*){return 1;}, nullptr,
    [](uint32_t col,const char*,int32_t value) { ++clicks; return col == 1 ? 1 : value; }};
  host.DrawProvider(fake,frame);
  assert(!clicks);
  assert(!host.Load("relative.dll"));
  assert(!host.Load(path.parent_path() / "missing.dll"));
  wchar_t system[MAX_PATH]{};
  assert(GetSystemDirectoryW(system, MAX_PATH));
  assert(!host.Load(std::filesystem::path(system) / "version.dll"));
  assert(host.Load(path.parent_path() / "ai.dll") && !host.Ready() && host.AiReady());
  assert(!host.Visit([](auto&){ assert(false); }));
  host.Stop();
  assert(ufc3_mod::ParsePath(L"game --ufc3_mod_plugin=\"C:/my file.dll\"") == L"C:/my file.dll");
  assert(ufc3_mod::ParsePath(L"game").empty());
  assert(ufc3_mod::ParsePath(L"game --ufc3_mod_plugin=") == L".");
  for (auto mode : {"short","version","null","reject"}) {
    SetEnvironmentVariableA("UFC3_PROBE", mode);
    assert(!host.Load(path));
    assert(!GetModuleHandleW(path.c_str()));
  }
  using Track = void(*)(std::atomic<int>*,std::atomic<int>*);
  const auto both = path.parent_path() / "both.dll";
  struct Case { const char* mode; int controls_stops, ai_stops; };
  for (auto test : {Case{nullptr,1,1}, Case{"null",1,0}, Case{"ai-null",1,1},
                    Case{"reject",0,0}, Case{"short",0,0}, Case{"version",0,0}}) {
    // Keep a reference to observe shutdown even when Load rejects one export.
    HMODULE probe = LoadLibraryW(both.c_str());
    assert(probe);
    std::atomic<int> controls{0}, ai{0};
    reinterpret_cast<Track>(GetProcAddress(probe,"Track"))(&controls,&ai);
    SetEnvironmentVariableA("UFC3_PROBE", test.mode);
    assert(host.Load(both) == (test.mode == nullptr));
    assert(host.Ready() == (test.mode == nullptr));
    assert(host.AiReady() == host.Ready());
    if (host.AiReady()) {
      std::thread poll([&] {
        assert(host.VisitAi([&](const auto&) {
          entered = true;
          while (!release) std::this_thread::yield();
          return true;
        }));
      });
      while (!entered) std::this_thread::yield();
      std::thread stop([&] { host.Stop(); });
      while (host.AiReady()) std::this_thread::yield();
      assert(!host.VisitAi([](const auto&) { return true; }));
      assert(!ai && !controls);
      release = true;
      poll.join();
      stop.join();
      entered = release = false;
    }
    host.Stop();
    assert(controls == test.controls_stops);
    assert(ai == test.ai_stops);
    FreeLibrary(probe);
    assert(!GetModuleHandleW(both.c_str()));
  }
  SetEnvironmentVariableA("UFC3_PROBE", nullptr);
  assert(host.Load(path) && host.Ready() && !host.AiReady());
  std::atomic<int> stops{0};
  auto module = GetModuleHandleW(path.c_str());
  assert(module);
  reinterpret_cast<Track>(GetProcAddress(module,"Track"))(&stops,nullptr);
  host.DrawProvider(fake,frame);
  assert(clicks==2);
  host.Visit([](auto& api) { assert(!api.block_loss(41,0,0) && api.block_loss(41,1,0)); });
  Ufc3UiV1 ui{[](const char*) {
    entered = true;
    while (!release) std::this_thread::yield();
    return 0;
  }};
  std::thread draw([&]{ host.Visit([&](auto& api){ api.draw(&ui,nullptr); }); });
  while (!entered) std::this_thread::yield();
  std::thread stop([&]{ host.Stop(); });
  while (host.Ready()) std::this_thread::yield();
  assert(stops == 0 && GetModuleHandleW(path.c_str()));
  assert(!host.Visit([](auto&){ assert(false); }));
  release = true;
  draw.join(); stop.join(); host.Stop();
  host.DrawProvider(fake,frame);
  assert(clicks==2);
  assert(stops == 1 && !GetModuleHandleW(path.c_str()));
  puts("provider load, validation, drain and unload passed");
}
