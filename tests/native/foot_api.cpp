#include "mod_loader.h"
#include <cassert>
#include <thread>

int main(int argc,char** argv) {
  using namespace ufc3_mod;
  assert(argc==5);
  Loader loader;
  std::string error;
  for(auto mode:{"version","size","null"}) {
    SetEnvironmentVariableA("BAD_FOOT",mode);
    assert(!loader.Load(argv[1]));
  }
  SetEnvironmentVariableA("BAD_FOOT",nullptr);
  assert(!loader.LoadAll({argv[1],argv[2]},error));
  assert(loader.LoadAll({argv[1],argv[3],argv[4]},error));
  std::atomic<bool> entered=false, release=false, done=false;
  std::thread draw([&]{assert(loader.VisitProportions([&](auto api){
    entered=true;
    while(!release) std::this_thread::yield();
    api.bind(nullptr);
  }));});
  while(!entered) std::this_thread::yield();
  std::thread stop([&]{loader.Stop();done=true;});
  while(loader.Ready()) std::this_thread::yield();
  assert(!done);
  release=true;
  draw.join();stop.join();
  assert(done && !loader.VisitProportions([](auto){}));
}
