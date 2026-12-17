#pragma once
#include "../../include/ufc3/proportions.h"
#include <bit>
#include <cmath>
#include <cstring>

namespace bd::gpu {
// Squared distances in game centimetres. Ignore ambiguous close contacts.
inline int FootOwner(const float d[2]) {
  int i=d[0]<d[1]?0:1;
  return d[i]<225 && d[1-i]>d[i]+100 ? i:-1;
}
inline float LoadScalar(const uint8_t* src) {
  uint32_t v;
  memcpy(&v,src,4);
  return std::bit_cast<float>(std::byteswap(v));
}
inline void StoreMatrix(uint8_t* dest,const float m[3][4]) {
  for(int i=0;i<3;i++) for(int j=0;j<4;j++) {
    auto x=std::byteswap(std::bit_cast<uint32_t>(m[i][j]));
    memcpy(dest+16*i+4*j,&x,4);
  }
}

// Stage every slot before committing any. Dispatch can exit early.
class ScopedFootDraw {
  struct Slot { uint8_t* ptr; uint8_t saved[48]; float next[3][4]; };
  Slot slots[20];
  unsigned count{};
  bool applied{};
  void (*report)(bool){};

 public:
  ScopedFootDraw()=default;
  ScopedFootDraw(const ScopedFootDraw&)=delete;
  bool Add(uint8_t* palette,int foot,int toe,const float* base,const Ufc3FootPatchV1& p) {
    return AddMatrix(palette,foot,p.foot,toe,p.toe,base);
  }
  bool AddMatrix(uint8_t* palette,int foot,const float matrix[3][4],int toe=-1,
                 const float (*tip)[4]=nullptr,const float* base=nullptr) {
    if(applied || foot<0 || foot>=20 || toe>=20 || toe==foot || toe< -1 ||
       count+1+(toe>=0)>20 || (toe>=0 && (!tip || !base))) return false;
    auto start=count;
    for(int which=0;which<=int(toe>=0);which++) {
      auto& slot=slots[start+which];
      slot.ptr=palette+48*(which?toe:foot);
      for(unsigned i=0;i<start;i++) if(slot.ptr==slots[i].ptr) return false;
      memcpy(slot.saved,slot.ptr,48);
      auto patch=which?tip:matrix;
      for(int i=0;i<3;i++) {
        for(int j=0;j<4;j++) {
          float v=j==3?LoadScalar(slot.saved+16*i+12):0;
          for(int k=0;k<3;k++) {
            float m=LoadScalar(slot.saved+16*i+4*k);
            v+=m*patch[k][j];
            if(which && j==3) {
              float delta=matrix[k][3]-base[k];
              for(int a=0;a<3;a++) delta+=matrix[k][a]*base[a];
              v+=(LoadScalar(slots[start].saved+16*i+4*k)-m)*delta;
            }
          }
          if(!std::isfinite(v)) return false;
          slot.next[i][j]=v;
        }
      }
    }
    count+=1+(toe>=0);
    return true;
  }
  bool Changed(uint8_t* ptr) const {
    for(unsigned i=0;i<count;i++)
      if(slots[i].ptr==ptr) return memcmp(ptr,slots[i].saved,48)!=0;
    return false;
  }
  void Apply(void (*verify)(bool)=nullptr) {
    report=verify;
    for(unsigned i=0;i<count;i++) StoreMatrix(slots[i].ptr,slots[i].next);
    applied=true;
  }
  ~ScopedFootDraw() {
    if(!applied) return;
    bool restored=true;
    for(unsigned i=0;i<count;i++) {
      memcpy(slots[i].ptr,slots[i].saved,48);
      if(report) restored&=!Changed(slots[i].ptr);
    }
    if(report) report(restored);
  }
};
}
