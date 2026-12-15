#include "mod_loader.h"
#include <cassert>

using namespace ufc3_mod;
int wmain(int argc, wchar_t** argv) {
  assert(argc == 2);
  assert(!GetModuleHandleW(argv[1]));
  assert(!Enabled());
  assert(!Load(L"") && !Load(L"probe.dll") && !Load(L"C:\\missing\\no.dll"));
  wchar_t system[MAX_PATH];
  GetSystemDirectoryW(system, MAX_PATH);
  assert(!Load(std::filesystem::path(system) / L"version.dll"));
  assert(!GetModuleHandleW(argv[1]));
  auto ref = LoadLibraryW(argv[1]);
  auto calls = reinterpret_cast<int(__cdecl*)()>(GetProcAddress(ref, "Calls"));
  assert(calls && !calls());
  assert(!Valid({}));
  assert(Load(argv[1]) && Enabled());
  auto bad = api;
  bad.version++;
  assert(!Valid(bad));
  bad = api;
  bad.size--;
  assert(!Valid(bad));
  bad = api;
  bad.on_poll = nullptr;
  assert(!Valid(bad));
  Stop();
  Stop();
  assert(calls() == 1 && !Enabled());
  FreeLibrary(ref);
  assert(!GetModuleHandleW(argv[1]));
}
