#pragma once
#include "../include/ufc3/mod_api.h"
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include <atomic>
#include <filesystem>
#include <mutex>

namespace ufc3_mod {
inline Ufc3ModV1 api{};
inline HMODULE module{};
inline std::mutex guard;
inline std::atomic<bool> enabled{};
inline bool Enabled() { return enabled.load(); }

inline bool Valid(const Ufc3ModV1& table) {
  return table.version == 1 && table.size == sizeof(table) &&
         table.on_frame && table.on_poll && table.shutdown;
}

inline bool Load(const std::filesystem::path& path) {
  if (!path.is_absolute() || path.extension() != L".dll" || path.native().starts_with(L"\\"))
    return false;
  std::lock_guard lock(guard);
  if (module) return false;
  auto dll = LoadLibraryExW(path.c_str(), nullptr,
                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!dll) return false;
  auto init = reinterpret_cast<Ufc3InitV1>(GetProcAddress(dll, "ufc3_mod_init_v1"));
  Ufc3ModV1 table{};
  table.size = sizeof(table);
  if (!init || init(1, &table) != 1 || !Valid(table)) {
    FreeLibrary(dll);
    return false;
  }
  api = table;
  module = dll;
  enabled = true;
  return true;
}

// Read only the process argument. A saved setting must never load code.
inline bool Start() {
  constexpr std::wstring_view option = L"--ufc3_mod_plugin";
  int count = 0;
  auto argv = CommandLineToArgvW(GetCommandLineW(), &count);
  if (!argv) return false;
  std::filesystem::path path;
  bool requested = false, valid = true;
  for (int i = 1; i < count; ++i) {
    std::wstring_view arg(argv[i]);
    if (!arg.starts_with(option)) continue;
    arg.remove_prefix(option.size());
    if (requested || !arg.starts_with(L"=")) { valid = false; break; }
    requested = true;
    path = arg.substr(1);
  }
  LocalFree(argv);
  return valid && (!requested || Load(path));
}
inline void Stop() {
  enabled = false;
  std::lock_guard lock(guard);
  if (!module) return;
  api.shutdown();
  api = {};
  FreeLibrary(module);
  module = nullptr;
}
}  // namespace ufc3_mod
