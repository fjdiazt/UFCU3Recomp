#pragma once
#include "../include/ufc3/mod_api.h"
#include <atomic>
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
  for (int i = 1; args && i < count; ++i) {
    std::wstring_view arg(args[i]);
    if (arg == L"--ufc3_mod_plugin" || arg.starts_with(key)) {
      if (!path.empty() || arg.size() <= key.size()) {
        path = L".";
        break;
      }
      path = arg.substr(key.size());
    }
  }
  LocalFree(args);
  return path;
}

// Start and stop on the app thread. UI and game callbacks can overlap.
class Loader {
  HMODULE module_ = nullptr;
  Ufc3ControlsV1 controls_{};
  Ufc3ModV1 ai_{};
  std::atomic<bool> ready_{false};
  std::shared_mutex lifetime_;

  template<class T>
  bool Init(FARPROC fn, T& table) {
    T candidate{};
    candidate.size = sizeof(T);
    using Entry = int32_t(__cdecl*)(uint32_t, T*);
    if (reinterpret_cast<Entry>(fn)(1, &candidate) != 1 || candidate.version != 1 ||
        candidate.size < sizeof(T) || !candidate.shutdown) return false;
    table = candidate;
    return true;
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
    auto ai = GetProcAddress(module_, "ufc3_mod_init_v1");
    if ((!controls && !ai) ||
        (controls && (!Init(controls, controls_) || !controls_.draw || !controls_.block_loss)) ||
        (ai && (!Init(ai, ai_) || !ai_.on_frame || !ai_.on_poll))) {
      Stop();  // Drain every negotiated table before unloading the shared DLL.
      return false;
    }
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

  void DrawProvider(const Ufc3UiV1& ui, const Ufc3FightV1& frame) {
    Visit([&](const auto& api) { api.draw(&ui, &frame); });
  }

  void Stop() {
    ready_.store(false);
    std::unique_lock lock(lifetime_);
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
} // namespace ufc3_mod
