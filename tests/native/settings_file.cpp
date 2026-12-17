#include "native/ufc_settings_file.h"
#include <cassert>
#include <windows.h>

using namespace ufc3_settings_menu;
using std::filesystem::path;
constexpr auto k = "studio_cheats_v1";

std::string Bytes(const path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

void MissingAndBounds(const path& p) {
  uint32_t v = 1;
  assert(!ReadPreference(p,k,&v) && v==0 && !exists(p));
  assert(WritePreference(p,k,UINT32_MAX) && ReadPreference(p,k,&v) && v==UINT32_MAX);
  assert(!ReadPreference(p,k,nullptr));
  for (auto bad : {"", "1", "A", "a.b", "x\nfullscreen"}) assert(!WritePreference(p,bad,1));
  assert(!WritePreference(p,nullptr,1) && !WritePreference(p,std::string(65,'a').c_str(),1));
  assert(WritePreference(p,"other_v1",42) && WritePreference(p,k,0));
  assert(ReadPreference(p,"other_v1",&v) && v==42);
  assert(ReadPreference(p,k,&v) && v==0);
}

void PreserveLauncherEdit(const path& p, std::string nl) {
  uint32_t v{};
  auto start = "# keep" + nl + "fullscreen = ";
  auto end = "[other]" + nl + "x = 7" + nl;
  std::ofstream(p,std::ios::binary) << start << "true" << nl << end;
  assert(!ReadPreference(p,k,&v));
  std::ofstream(p,std::ios::binary) << start << "false" << nl << end;
  assert(WritePreference(p,k,9));
  assert(Bytes(p)==start+"false"+nl+"ufc3_plugin_studio_cheats_v1 = 9"+nl+end);
}

void RejectBadInput(const path& p) {
  for (auto raw : {"-1","4294967296","\"1\"","true","1.0"}) {
    std::ofstream(p,std::ios::binary) << "ufc3_plugin_studio_cheats_v1 = " << raw;
    uint32_t v=7;
    assert(!ReadPreference(p,k,&v) && v==0);
  }
  std::ofstream(p,std::ios::binary) << "[broken";
  assert(!WritePreference(p,k,9) && Bytes(p)=="[broken");
  std::ofstream(p,std::ios::binary) << "fullscreen = false";
  for (DWORD share : {DWORD(0),DWORD(FILE_SHARE_READ)}) {
    auto h=CreateFileW(p.c_str(),GENERIC_READ,share,nullptr,OPEN_EXISTING,0,nullptr);
    assert(h!=INVALID_HANDLE_VALUE && !WritePreference(p,k,9));
    CloseHandle(h);
    assert(Bytes(p)=="fullscreen = false");
  }
}

int main() {
  auto dir=path("out/test") / ("settings-" + std::to_string(GetCurrentProcessId()));
  assert(create_directory(dir));
  auto p=dir/"ufc3.toml";
  MissingAndBounds(p);
  PreserveLauncherEdit(p,"\r\n");
  PreserveLauncherEdit(p,"\n");
  RejectBadInput(p);
  const std::string malformed = "ufc3_plugin_studio_cheats_v1 = 1\r";
  std::ofstream(p,std::ios::binary) << malformed;
  uint32_t value=1;
  assert(!ReadPreference(p,k,&value) && value==0);
  assert(!WritePreference(p,k,0) && Bytes(p)==malformed);
  const std::string mixed = "\xEF\xBB\xBF# keep\nfullscreen = false\r\n";
  std::ofstream(p,std::ios::binary) << mixed << "ufc3_plugin_studio_cheats_v1 = 2\n[other]\r\nx = 7";
  assert(WritePreference(p,k,1));
  assert(Bytes(p)==mixed+"ufc3_plugin_studio_cheats_v1 = 1\n[other]\r\nx = 7");
  std::ofstream(p,std::ios::binary) << "ufc3_plugin_studio_cheats_v1 = 1 # offline\n";
  assert(WritePreference(p,k,2));
  assert(Bytes(p)=="ufc3_plugin_studio_cheats_v1 = 2 # offline\n");
  const std::string quoted = "note = \"\"\"\nufc3_plugin_studio_cheats_v1 = 1\n\"\"\"\nufc3_plugin_studio_cheats_v1 = 2\n";
  std::ofstream(p,std::ios::binary) << quoted;
  assert(!WritePreference(p,k,2) && Bytes(p)==quoted);
  assert(remove(p) && remove(dir));
  puts("settings file passed");
}
