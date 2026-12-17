#include "mod_loader.h"
#include <cassert>
#include <thread>
#include <cstdio>

std::atomic<bool> entered, release;
using namespace ufc3_mod;
void ParseRepeated() {
  assert(ParsePaths(L"game") == Paths{});
  assert(!ParsePaths(L"game --ufc3_mod_plugin="));
  assert(!ParsePaths(L"game --ufc3_mod_plugin"));
  assert(!ParsePaths(L"game --ufc3_mod_plugin_bad=x"));
  auto p = ParsePaths(L"game \"--ufc3_mod_plugin=C:/a b,;=1.dll\" --ufc3_renderer=native --ufc3_mod_plugin=D:/b.dll");
  assert((p == Paths{L"C:/a b,;=1.dll", L"D:/b.dll"}));
  assert((ParsePaths(L"game --ufc3_mod_plugin=\"C:/my file.dll\"") == Paths{L"C:/my file.dll"}));
}

void DrainSet(Loader& host, const Paths& paths) {
  std::atomic<int> count{};
  auto wait = [&]{ ++count; while (!release) std::this_thread::yield(); };
  std::thread draw([&]{ assert(host.WithControls([&](auto tables){ assert(tables.size()==2); wait(); })); });
  std::thread poll([&]{ assert(host.VisitAi([&](auto&){ wait(); return true; })); });
  while (count != 2) std::this_thread::yield();
  std::thread stop([&]{ host.Stop(); });
  while (host.Ready() || host.AiReady()) std::this_thread::yield();
  for (auto& path : paths) assert(GetModuleHandleW(path.c_str()));
  release = true;
  draw.join(); poll.join(); stop.join(); host.Stop();
  release = false;
  for (auto& path : paths) assert(!GetModuleHandleW(path.c_str()));
}

void IndependentClicks(Loader& host) {
  static size_t selected;
  Ufc3FightV1 frame{41,1,{{10,20},{15,20}}};
  Ufc3UiV1 fake{[](const char*){return 1;},nullptr,
    [](uint32_t col,const char*,int32_t) { return int(selected==1 && col==0); }};
  size_t calls=0;
  host.VisitIndexed([&](size_t index, const auto& table){
    selected=index;
    assert(index==calls++);
    table.draw(&fake,&frame);
    assert(table.block_loss(41,0,0)==int(index==1));
  });
  assert(calls==2);
}

void ReverseRollback(Loader& host, const Paths& paths) {
  using Observe = void(*)(void(*)(int), int);
  static std::vector<int> order;
  HMODULE refs[2]{};
  for (int i=0; i<2; ++i) {
    refs[i]=LoadLibraryW(paths[i].c_str());
    assert(refs[i]);
    auto observe=reinterpret_cast<Observe>(GetProcAddress(refs[i],"ObserveStop"));
    assert(observe);
    observe([](int tag){ order.push_back(tag); },i);
  }
  std::string error;
  SetEnvironmentVariableA("UFC3_PROBE","ai-null");
  assert(!host.LoadAll(paths,error) && !host.Ready() && !host.AiReady());
  SetEnvironmentVariableA("UFC3_PROBE",nullptr);
  assert((order == std::vector<int>{1,0}));
  for (auto ref : refs) FreeLibrary(ref);
  for (auto& path : paths) assert(!GetModuleHandleW(path.c_str()));
}

void AtomicLoad(std::filesystem::path a) {
  auto dir = a.parent_path();
  auto b = dir / L"other, controls.dll", ai = dir / L"ai.dll", both = dir / L"both.dll";
  auto alias = dir / L"alias.dll";
  std::filesystem::copy_file(a,b,std::filesystem::copy_options::overwrite_existing);
  if (!std::filesystem::exists(alias)) std::filesystem::create_hard_link(a,alias);
  Loader host;
  std::string error;
  for (auto paths : {Paths{a,b,ai}, Paths{ai,b,a}, Paths{both,a}}) {
    assert(host.LoadAll(paths,error) && host.Ready() && host.AiReady());
    IndependentClicks(host);
    DrainSet(host,paths);
  }
  for (auto bad : Paths{ai,dir/L"BOTH.dll",L"relative.dll",L"\\\\server\\a.dll",dir/L"missing.dll"}) {
    assert(!host.LoadAll({both,bad},error) && !error.empty());
    assert(!host.Ready() && !host.AiReady() && !GetModuleHandleW(both.c_str()));
  }
  assert(!host.LoadAll({a,alias},error));
  std::filesystem::remove(alias);
  ReverseRollback(host,{a,both});
  std::filesystem::remove(b);
}

void SettingsBeforeReady(const std::filesystem::path& ordinary) {
  static Loader host;
  static int reads;
  const auto dir=ordinary.parent_path();
  auto probe=dir/"settings.dll";
  const Ufc3SettingsV1 settings{sizeof(Ufc3SettingsV1),1,
    [](const char* key,uint32_t* value) {
      assert(!host.Ready() && !host.AiReady() && std::string_view(key)=="probe_v1");
      ++reads;
      *value=1;
      return 1;
    },
    [](const char*,uint32_t){ assert(false); return 0; }};
  std::string error;
  assert(host.LoadAll({ordinary,probe},error,&settings) && reads==1);
  assert(host.VisitIndexed([](size_t i,const auto& table){
    assert(table.block_loss(41,0,0)==int(i==1));
  }));
  host.Stop();
  assert(host.LoadAll({probe},error) && reads==1);
  host.Stop();
  assert(!host.LoadAll({probe,dir/"ai.dll",dir/"both.dll"},error,&settings) && reads==1);
  assert(!host.Ready() && !host.AiReady());
}

int main(int argc, char** argv) {
  assert(argc == 2);
  ufc3_mod::Loader host;
  std::filesystem::path path(argv[1]);
  ParseRepeated();
  SettingsBeforeReady(path);
  AtomicLoad(path);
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
