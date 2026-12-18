#include "mod_reads.h"
#include <cassert>
using namespace ufc3_mod;
int main() {
  uint8_t bytes[32]{};
  bytes[4]=0x12; bytes[5]=0x34; bytes[6]=0x56; bytes[7]=0x78;
  uint32_t blue{}, red{};
  auto reject=[](int side, uint32_t offset) {
    uint32_t out=42;
    bool ok=reads.read_u32(side,offset,&out);
    assert(!ok && out==0);
  };
  reject(0,0);
  bool valid=true;
  uint32_t second=8;
  {
    ReadScope frame([&](int side){return valid ? (side==0 ? 4u : second) : 0u;},
        [&](uint32_t a)->const uint8_t* { return valid && a+uint64_t(4)<=16 ? bytes+a : nullptr; });
    assert(reads.read_u32(0,0,&blue) && reads.read_u32(1,0,&red));
    assert(blue==0x12345678 && red!=blue);
    assert(reads.read_u32(-1,4,&red) && red==blue);
    reject(2,0); reject(-2,0); reject(0,UINT32_MAX); reject(-1,UINT32_MAX);
    reject(-1,13); reject(-1,16);
    second=0; reject(1,0);
    valid=false; reject(0,0); reject(-1,4);
  }
  reject(-1,4);
}
