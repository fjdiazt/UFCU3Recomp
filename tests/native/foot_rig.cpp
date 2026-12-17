#include "native/ufc_foot_draw.h"
#include <cassert>
using namespace bd::gpu;
int main() {
  float a[]={5,400}, b[]={300,4}, close[]={5,12}, missing[]={500,700};
  assert(FootOwner(a)==0);
  assert(FootOwner(b)==1);
  assert(FootOwner(close)==-1);
  assert(FootOwner(missing)==-1);
}
