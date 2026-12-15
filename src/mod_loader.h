#pragma once
#include "../include/ufc3/mod_api.h"
#include <atomic>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <shared_mutex>
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")

namespace ufc3_mod {

// Only explicit command-line input can select executable code. Ignore saved cvars.
inline std::filesystem::path ParsePath(const wchar_t* command) {
  int count = 0;
  auto args = CommandLineToArgvW(command, &count);
  std::filesystem::path path;
  constexpr std::wstring_view key = L"--ufc3_mod_plugin=";
  if (!args) return L".";
  for (int i = 1; i < count; ++i) {
    std::wstring_view arg(args[i]);
    if (arg.starts_with(L"--ufc3_mod_plugin")) {
      if (!path.empty() || !arg.starts_with(key) || arg.size() <= key.size()) {
        path = L".";
        break;
      }
      path = arg.substr(key.size());
    }
  }
  LocalFree(args);
  return path;
}

inline bool Valid(const Ufc3ModV2& table) {
  return table.version == 2 && table.size == sizeof(table) &&
         table.on_frame && table.on_poll && table.commit_poll && table.neutral && table.shutdown;
}

// Start and stop on the app thread. UI and game callbacks can overlap.
class Loader {
  HMODULE module_ = nullptr;
  Ufc3ControlsV1 controls_{};
  Ufc3ModV2 ai_{};
  std::atomic<bool> ai_ready_{false};
  std::mutex ai_guard_;
  std::atomic<bool> ready_{false};
  std::shared_mutex lifetime_;

  bool InitAi(FARPROC fn) {
    Ufc3ModV2 table{};
    table.size = sizeof(table);
    if (reinterpret_cast<Ufc3InitV2>(fn)(2, &table) != 1) return false;
    ai_ = table;  // Include the fixed shutdown prefix even on failed validation.
    return Valid(ai_);
  }

  bool InitControls(FARPROC fn) {
    Ufc3ControlsV1 table{};
    table.size = sizeof(table);
    using Entry = int32_t(__cdecl*)(uint32_t, Ufc3ControlsV1*);
    if (reinterpret_cast<Entry>(fn)(1, &table) != 1 || table.version != 1 ||
        table.size < sizeof(table) || !table.shutdown) return false;
    controls_ = table;
    return table.draw && table.block_loss;
  }

 public:
  bool Load(const std::filesystem::path& path) {
    if (path.empty()) return true;
    std::error_code error;
    if (module_ || !path.is_absolute() || path.native().starts_with(L"\\") ||
        path.extension() != L".dll" || !std::filesystem::is_regular_file(path, error)) return false;
    module_ = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module_) return false;
    auto controls = GetProcAddress(module_, "ufc3_mod_controls_v1");
    auto ai = GetProcAddress(module_, "ufc3_mod_init_v2");
    if ((!controls && !ai) ||
        (controls && !InitControls(controls)) ||
        (ai && !InitAi(ai))) {
      Stop();  // Drain every negotiated table before unloading the shared DLL.
      return false;
    }
    ai_ready_.store(ai != nullptr);
    ready_.store(controls != nullptr);
    return true;
  }

  bool Ready() const { return ready_.load(); }

  template<class F> bool Visit(F fn) {
    if (!Ready()) return false;
    std::shared_lock lock(lifetime_);
    if (!Ready()) return false;
    fn(controls_);
    return true;
  }

  bool AiReady() const { return ai_ready_.load(); }

  // AI callbacks are serialized and cannot wait behind Settings or file I/O.
  template<class F> bool VisitAi(F fn) {
    std::unique_lock lock(ai_guard_, std::try_to_lock);
    return lock && AiReady() && fn(ai_);
  }

  void DrawProvider(const Ufc3UiV1& ui, const Ufc3FightV1& frame) {
    Visit([&](const auto& api) { api.draw(&ui, &frame); });
  }

  void Stop() {
    ready_.store(false);
    ai_ready_.store(false);
    std::scoped_lock lock(lifetime_, ai_guard_);
    if (!module_) return;
    if (ai_.shutdown) ai_.shutdown();
    if (controls_.shutdown) controls_.shutdown();
    controls_ = {};
    ai_ = {};
    FreeLibrary(module_);
    module_ = nullptr;
  }
};

inline Loader provider;
inline std::atomic<uint32_t> bound{};
inline uint64_t generation;
void Frame(uint8_t* base);
void ClearInput(uint8_t* base, uint32_t brain, uint32_t buttons, uint32_t axes);
bool Poll(uint8_t* base, double selector, int& result);
inline bool Enabled() { return provider.AiReady(); }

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
  return provider.VisitAi([&](const auto& api) {
    if (call(api, Side(corner)) != 1) return false;
    auto now = refresh();
    if (!Enabled() || !Eligible(now, corner, id) || frame.generation != now.generation ||
        frame.linked != now.linked || frame.tick != now.tick) return false;
    for (int i : {0, 1}) {
      auto a = frame.fighters[i], b = now.fighters[i];
      if (a.id != b.id || a.cpu != b.cpu || a.position != b.position) return false;
    }
    if (poll) api.commit_poll();
    return true;
  });
}

template<class Refresh>
bool Neutral(const Ufc3FrameV1& frame, int corner, int id, Refresh refresh) {
  return Checked(frame, corner, id, [&](const auto& api, int side) { return api.neutral(&frame, side); }, refresh);
}

template<class Refresh>
bool Dispatch(const Ufc3FrameV1& frame, int corner, int id, int script, double selector,
              int& result, Refresh refresh) {
  if (script < 0 || !std::isfinite(selector) || selector < INT32_MIN ||
      selector > INT32_MAX || std::trunc(selector) != selector) return false;
  int32_t value{};
  auto poll = [&](const auto& api, int side) { return api.on_poll(&frame, side, script, int32_t(selector), &value); };
  if (!Checked(frame, corner, id, poll, refresh, true)) return false;
  result = value;
  return true;
}

}  // namespace ufc3_mod
