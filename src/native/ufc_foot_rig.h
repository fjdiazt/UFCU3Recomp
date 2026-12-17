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
void ObserveEditor(uint8_t* base);
void ObserveRoster(uint8_t* base,uint32_t serial);
bool FootPosition(const FootActor&,unsigned side,float out[3]);
void SetFootRoster(const Ufc3RosterV1&,const FootActor*);
void ObserveModel(uint8_t* base,uint32_t model);
void PrepareFootDraw(uint32_t device,ScopedFootDraw& draw);
}
