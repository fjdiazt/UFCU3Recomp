#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include "../../include/ufc3/proportions.h"

namespace bd::gpu {
struct FootActor { uint32_t id{}, instance{}, ankle[2]{}; };
class ScopedFootDraw;
bool FootEnabled();
uint32_t FootEpoch();
void NoteCafPackage(std::string_view package,bool writing);
void NoteCafClose(bool success);
inline bool CreatedSlot(uint32_t id,uint64_t empty) {
  return id>=1200 && id<1240 && (empty&(uint64_t{1}<<(id-1200)));
}
// One-based named bone, zero when absent. Pose buffers may be reallocated.
inline uint32_t AnkleAddress(uint32_t pose,uint32_t count,uint32_t bone) {
  if(!bone || bone>count || count>512 || !pose || pose>UINT32_MAX-64*count) return 0;
  return pose+64*(bone-1)+48;
}
void ObserveEditor(uint8_t* base);
void ObserveRoster(uint8_t* base,uint32_t serial);
bool FootPosition(const FootActor&,unsigned side,float out[3]);
void SetFootRoster(const Ufc3RosterV1&,const FootActor*);
void ObserveModel(uint8_t* base,uint32_t model);
void PrepareFootDraw(uint32_t device,ScopedFootDraw& draw);
}
