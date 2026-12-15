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
  assert(!host.Load("relative.dll"));
  assert(!host.Load(path.parent_path() / "missing.dll"));
  wchar_t system[MAX_PATH]{};
  assert(GetSystemDirectoryW(system, MAX_PATH));
  assert(!host.Load(std::filesystem::path(system) / "version.dll"));
  assert(host.Load(path.parent_path() / "ai.dll") && !host.Ready());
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
  SetEnvironmentVariableA("UFC3_PROBE", nullptr);
  assert(host.Load(path) && host.Ready());
  std::atomic<int> stops{0};
  auto module = GetModuleHandleW(path.c_str());
  assert(module);
  reinterpret_cast<void(*)(std::atomic<int>*)>(GetProcAddress(module,"Track"))(&stops);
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
  assert(stops == 1 && !GetModuleHandleW(path.c_str()));
  puts("provider load, validation, drain and unload passed");
}
