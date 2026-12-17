#include "native/ufc_foot_draw.h"
#include <array>
#include <cassert>
using namespace bd::gpu;
int main() {
  std::array<unsigned char,20*48> bytes{};
  Ufc3FootPatchV1 p{};
  for(unsigned i=0;i<3;i++) p.foot[i][i]=p.toe[i][i]=1;
  for(int k=0;k<20;k++) StoreMatrix(bytes.data()+48*k,p.foot);
  float flex[3][4]={{0,-1,0,10},{1,0,0,-10},{0,0,1,0}};
  StoreMatrix(bytes.data()+96,flex);
  auto original=bytes;
  p.foot[0][0]=1.2f;
  p.toe[0][0]=1.4f;
  p.toe[0][3]=-2;
  float b[]={10,0,0};
  for(int n=0;n<2;n++) {
    ScopedFootDraw draw;
    assert(draw.Add(bytes.data(),0,2,b,p));
    assert(!draw.Add(bytes.data(),0,3,b,p));
    assert(!draw.Add(bytes.data(),20,-1,b,p));
    assert(bytes==original);
    assert(draw.Add(bytes.data(),3,-1,b,p));
    for(int i=4;i<20;i++) assert(draw.AddMatrix(bytes.data(),i,p.foot));
    draw.Apply();
    assert(draw.Changed(bytes.data()+48*19));
    assert(!memcmp(bytes.data()+48,original.data()+48,48));
    auto m=bytes.data()+96;
    assert(std::abs(LoadScalar(m+12)-12)<.0001f);
    assert(std::abs(10*LoadScalar(m+16)+LoadScalar(m+28))<.0001f);
  }
  assert(bytes==original);
}
