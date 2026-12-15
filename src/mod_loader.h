#pragma once
#include "../include/ufc3/mod_api.h"
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include <atomic>
#include <cmath>
#include <filesystem>
#include <mutex>

namespace ufc3_mod {
inline Ufc3ModV2 api{};
inline HMODULE module{};
inline std::mutex guard;
inline std::atomic<uint32_t> bound{};
inline uint64_t generation;
void Frame(uint8_t* base);
void ClearInput(uint8_t* base, uint32_t brain, uint32_t buttons, uint32_t axes);
bool Poll(uint8_t* base, double selector, int& result);
inline std::atomic<bool> enabled{};
inline bool Enabled() { return enabled.load(); }

inline bool Valid(const Ufc3ModV2& table) {
  return table.version == 2 && table.size == sizeof(table) &&
         table.on_frame && table.on_poll && table.commit_poll && table.neutral && table.shutdown;
}

inline bool Load(const std::filesystem::path& path) {
  if (!path.is_absolute() || path.extension() != L".dll" || path.native().starts_with(L"\\"))
    return false;
  std::lock_guard lock(guard);
  if (module) return false;
  auto dll = LoadLibraryExW(path.c_str(), nullptr,
                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!dll) return false;
  auto init = reinterpret_cast<Ufc3InitV2>(GetProcAddress(dll, "ufc3_mod_init_v2"));
  Ufc3ModV2 table{};
  table.size = sizeof(table);
  const bool initialized = init && init(2, &table) == 1;
  if (!initialized || !Valid(table)) {
    if (initialized && table.shutdown) table.shutdown();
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
inline int Side(int corner) { return 1 - corner; }

inline bool Eligible(const Ufc3FrameV1& frame, int corner, int id) {
  return frame.generation && frame.phase == UFC3_LIVE && (corner == 0 || corner == 1) &&
         id > 0 && frame.fighters[Side(corner)].cpu && frame.fighters[Side(corner)].id == id &&
         frame.fighters[corner].id > 0 && frame.fighters[corner].id != id;
}

template<class Call, class Refresh>
bool Checked(const Ufc3FrameV1& frame, int corner, int id, Call call, Refresh refresh,
             bool poll = false) {
  if (!Eligible(frame, corner, id)) return false;
  std::unique_lock lock(guard, std::try_to_lock);
  if (!lock || !Enabled() || call(Side(corner)) != 1) return false;
  auto now = refresh();
  if (!Enabled() || !Eligible(now, corner, id) || frame.generation != now.generation ||
      frame.linked != now.linked || frame.tick != now.tick) return false;
  for (int i : {0, 1}) {
    auto a = frame.fighters[i], b = now.fighters[i];
    if (a.id != b.id || a.cpu != b.cpu || a.position != b.position) return false;
  }
  if (poll) api.commit_poll();
  return true;
}

template<class Refresh>
bool Neutral(const Ufc3FrameV1& frame, int corner, int id, Refresh refresh) {
  return Checked(frame, corner, id, [&](int side) { return api.neutral(&frame, side); }, refresh);
}

template<class Refresh>
bool Dispatch(const Ufc3FrameV1& frame, int corner, int id, int script, double selector,
              int& result, Refresh refresh) {
  if (script < 0 || !std::isfinite(selector) || selector < INT32_MIN ||
      selector > INT32_MAX || std::trunc(selector) != selector) return false;
  int32_t value{};
  auto poll = [&](int side) { return api.on_poll(&frame, side, script, int32_t(selector), &value); };
  if (!Checked(frame, corner, id, poll, refresh, true)) return false;
  result = value;
  return true;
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
