#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include "../../include/ufc3/proportions.h"

namespace bd::gpu {
// Shared roster and CAF bind coordinates in centimetres, before fighter scaling.
inline constexpr struct Anchor { std::string_view name; float x,y,z; } anchors[] = {
  {"Bip L Foot",31.7f,-12.7f,0}, {"Bip R Foot",-31.7f,-12.7f,0},
  {"Bip Pelvis",0,-91.6f,0}, {"Bip Spine2",0,-131,0}, {"Bip Head",0,-163.6f,-3},
  {"Bip Spine1",0,-117,0}, {"Bip Spine",0,-102.2f,0}, {"Bip Neck",0,-152.5f,0},
  {"Bip L Thigh",10.6f,-91.6f,0}, {"Bip R Thigh",-10.6f,-91.6f,0},
  {"Bip L Calf",21.2f,-52.1f,0}, {"Bip R Calf",-21.2f,-52.1f,0},
  {"Bip L UpperArm",18.7f,-145.6f,0}, {"Bip R UpperArm",-18.7f,-145.6f,0},
  {"Bip L Forearm",41.9f,-132.3f,0}, {"Bip R Forearm",-41.9f,-132.3f,0},
  {"Bip L Hand",61.9f,-120.7f,-13.4f}, {"Bip R Hand",-61.9f,-120.7f,-13.4f}
};
struct FootActor { uint32_t id{}, instance{}, bone[std::size(anchors)]{}; };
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
bool BindActor(uint8_t* base,uint32_t ch,uint32_t id,FootActor& actor);
void ObserveRoster(uint8_t* base,uint32_t serial);
bool JointPosition(const FootActor&,unsigned joint,float out[3]);
void SetFootRoster(const Ufc3RosterV1&,const FootActor*);
void ObserveModel(uint8_t* base,uint32_t model);
void PrepareFootDraw(uint32_t device,ScopedFootDraw& draw);
}
