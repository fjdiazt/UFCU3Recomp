#include "probe.cpp"
#include <ufc3/proportions.h>
extern "C" __declspec(dllexport) int32_t __cdecl ufc3_mod_proportions_v1(uint32_t v,Ufc3ProportionsV1* out) {
  if(v!=1 || out->size!=sizeof(*out)) return 0;
  *out={sizeof(*out),1,[](const Ufc3RosterV1*){},[](const Ufc3ShapeUiV1*,uint32_t){},
        [](uint32_t,uint32_t,const Ufc3FootFrameV1*,Ufc3FootPatchV1*){return 0;}};
  char mode[16]{};
  GetEnvironmentVariableA("BAD_FOOT",mode,sizeof(mode));
  if(*mode=='v') out->version=0;
  if(*mode=='s') out->size=0;
  if(*mode=='n') out->patch=nullptr;
  return 1;
}
