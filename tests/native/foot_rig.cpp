#include "native/ufc_foot_draw.h"
#include "native/ufc_foot_rig.h"
#include <cassert>
using namespace bd::gpu;
int main() {
  float a[]={5,400}, b[]={300,4}, close[]={5,12}, missing[]={500,700};
  assert(FootOwner(a)==0);
  assert(FootOwner(b)==1);
  assert(FootOwner(close)==-1);
  assert(FootOwner(missing)==-1);
  assert(AnkleAddress(0x10000,14,14)==0x10000+13*64+48);
  assert(AnkleAddress(0x11000,14,14)==0x11000+13*64+48);
  assert(!AnkleAddress(0x10000,13,14));
  assert(!AnkleAddress(0x10000,512,0));
  assert(!AnkleAddress(0xfffffffc,512,1));
  assert(!CreatedSlot(1200,0));
  assert(!CreatedSlot(1200,2));
  assert(CreatedSlot(1201,2));
}
