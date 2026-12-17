#include "ufc_foot_rig.h"
#include "ufc_foot_draw.h"
#include "../mod_loader.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include "core/memory_helpers.h"
#include "ufc_native.h"
#include "ufc_resources.h"

REXCVAR_DEFINE_BOOL(ufc3_foot_trace, false, "ufc3", "Trace fighter foot model and draw bindings");

namespace bd::gpu {
bool SvrStreamInfo(u32 device_guest,u32 n,u32& dword0,u32& dword1,u32& stride);
namespace {
using Point=std::array<float,3>;
struct Piece {
  uint32_t vertices;
  int foot[2]{-1,-1},toe[2]{-1,-1};
  uint32_t groups[20]{};
  uint8_t joint[20]{}; // One-based anchor per palette slot.
  bool body{};
  Point samples[5];
  Ufc3FootFrameV1 frame[2]{};
};
std::vector<Piece> pieces;
std::atomic<uint32_t> active;
std::mutex lock;
FootActor fighters[2];
bool editing;
Ufc3FootFrameV1 frames[2][2];
unsigned traced[2][2];
bool bodyTraced[2];
unsigned primary[2][2];

void CheckRestore(bool restored) {
  static std::atomic<bool> logged;
  if(!restored || !logged.exchange(true)) REXLOG_INFO("[foot] restored {}",restored);
}

bool Trace() {
  static const bool trace=REXCVAR_GET(ufc3_foot_trace);
  return trace;
}
uint32_t Word(const uint8_t* p) {
  uint32_t v;
  memcpy(&v,p,4);
  return std::byteswap(v);
}
Point Position(const uint8_t* p) {
  return {LoadScalar(p),LoadScalar(p+4),LoadScalar(p+8)};
}
unsigned SampleAt(unsigned n,unsigned i) { return (n-1)*i/4; }

// Use the weighted region only. Hands can share the same stream as feet.
Ufc3FootFrameV1 Measure(const uint8_t* pos,const uint8_t* weights,unsigned n,unsigned nw,int foot,int toe) {
  float heel=-1000,sole=-1000,front=1000;
  Point hinge{},back{};
  float blend=0;
  for(unsigned i=0;i<n;i++) {
    auto p=Position(pos+i*28);
    for(unsigned j=0;j<nw;j++) {
      auto w=weights+(i*nw+j)*8;
      if(*w!=foot && *w!=toe) continue;
      float weight=LoadScalar(w+4);
      if(!(weight>0 && weight<=1)) continue;
      if(p[2]>heel) {heel=p[2];back=p;}
      sole=std::max(sole,p[1]);
      front=std::min(front,p[2]);
      if(*w==toe) {
        float mixed=weight*(1-weight);
        blend+=mixed;
        for(int k=0;k<3;k++) hinge[k]+=mixed*p[k];
      }
    }
  }
  if(blend<.1f || heel-front<12 || heel-front>50) return {};
  for(auto& x:hinge) x/=blend;
  float dx=hinge[0]-back[0],dz=hinge[2]-heel,len=std::hypot(dx,dz);
  if(!(dz< -5 && std::abs(dx)<len*.5f)) return {};
  return {{back[0],sole,heel},{hinge[0],hinge[1],hinge[2]},
          {dx/len,0,dz/len},{-dz/len,0,dx/len},{0,-1,0},.1f};
}
float Match(const Piece& piece,const uint8_t* v) {
  float dot=0,len=0;
  Point live[5];
  for(unsigned i=0;i<5;i++) {
    live[i]=Position(v+56*SampleAt(piece.vertices,i));
    for(int j=0;j<3;j++) {
      float a=piece.samples[i][j];
      dot+=a*live[i][j];
      len+=a*a;
    }
  }
  float scale=dot/len;
  if(!(scale>.6f && scale<1.5f)) return 0;
  for(int i=0;i<5;i++) for(int j=0;j<3;j++)
    if(!(std::abs(live[i][j]-scale*piece.samples[i][j])<2)) return 0;
  return scale;
}
}
bool FootEnabled() {
  return g_ufc3_native && (ufc3_mod::provider.HasProportions() || Trace());
}
uint32_t FootEpoch() { return active.load(); }
void SetFootRoster(const Ufc3RosterV1& roster,const FootActor* actors) {
  std::lock_guard guard(lock);
  active=0;
  editing=roster.context!=UFC3_SHAPE_FIGHT;
  if(actors) std::copy_n(actors,2,fighters);
  memset(frames,0,sizeof frames);
  memset(traced,0,sizeof traced);
  memset(bodyTraced,0,sizeof bodyTraced);
  memset(primary,0,sizeof primary);
  ufc3_mod::provider.VisitProportions([&](const auto& api){api.bind(actors?&roster:nullptr);});
  active=roster.generation;
  if(Trace()) REXLOG_INFO("[foot] roster {} context {} mask {} ids {} {}",FootEpoch(),roster.context,
                          roster.availableMask,roster.keys[0].id,roster.keys[1].id);
}

void ObserveModel(uint8_t* base,uint32_t model) {
  auto p=base+model;
  if(Word(p)!=0x4a424f59) return;
  auto size=Word(p+4),mc=Word(p+24),mo=Word(p+28),bc=Word(p+32),bo=Word(p+40);
  p+=8;
  if(mc>512 || bc>512 || mo>size || bo>size || 184*mc>size-mo || 80*bc>size-bo) return;
  uint32_t groups[512]{};
  ufc3_mod::provider.VisitProportions([&](const auto& api) {
    if(!api.body) return;
    for(unsigned i=0;i<bc;i++) {
      auto bone=p+bo+80*i;
      char name[17]{};
      memcpy(name,bone,16);
      groups[i]=api.body->group(name);
      auto parent=Word(bone+48);
      if(!groups[i] && parent<i) groups[i]=groups[parent];
    }
  });
  for(unsigned i=0;i<mc;i++) {
    auto h=p+mo+184*i;
    auto cnt=Word(h+8),n=Word(h),pos=Word(h+104),nw=Word(h+92),weights=Word(h+108);
    auto layers=Word(h+100);
    if(cnt>20 || !n || n>65535 || pos>size || !layers || layers>7 || (28*n+4)*layers>size-pos ||
       nw>5 || !nw || weights>size || nw*8*n>size-weights) continue;
    Piece piece{n};
    for(unsigned j=0;j<cnt;j++) {
      unsigned id=Word(h+12+4*j);
      if(!id || id>bc) continue;
      auto s=reinterpret_cast<const char*>(p+bo+80*(id-1));
      std::string_view name(s,strnlen(s,16));
      if(groups[id-1]!=UINT32_MAX) piece.groups[j]=groups[id-1];
      piece.body|=piece.groups[j]!=0;
      for(unsigned k=0;k<std::size(anchors);k++)
        if(anchors[k].name==name) piece.joint[j]=k+1;
      if(name=="Bip L Foot") piece.foot[0]=j;
      if(name=="Bip R Foot") piece.foot[1]=j;
      if(name=="Bip L Toe0") piece.toe[0]=j;
      if(name=="Bip R Toe0") piece.toe[1]=j;
    }
    if(!piece.body && piece.foot[0]<0 && piece.foot[1]<0) continue;
    // Facial meshes prefix the base positions with one offset per morph layer.
    auto start=p+pos+4*layers;
    for(unsigned j=0;j<5;j++) piece.samples[j]=Position(start+28*SampleAt(n,j));
    for(int j=0;j<2;j++) if(piece.foot[j]>=0 && piece.toe[j]>=0)
      piece.frame[j]=Measure(start,p+weights,n,nw,piece.foot[j],piece.toe[j]);
    std::lock_guard guard(lock);
    auto existing=std::find_if(pieces.begin(),pieces.end(),[&](auto& other){
        return other.vertices==n && !memcmp(other.samples,piece.samples,sizeof piece.samples) &&
          !memcmp(other.groups,piece.groups,sizeof piece.groups) &&
          !memcmp(other.joint,piece.joint,sizeof piece.joint) && !memcmp(other.toe,piece.toe,sizeof piece.toe);
    });
    // Keep reused meshes through consecutive fights and CAF outfit changes.
    if(existing!=pieces.end()) pieces.erase(existing);
    else if(pieces.size()>=512) pieces.erase(pieces.begin());
    pieces.push_back(piece);
    if(Trace()) REXLOG_INFO("[foot] mesh {} frames {} {}",n,piece.frame[0].unitsPerMm,piece.frame[1].unitsPerMm);
  }
}
void PrepareFootDraw(uint32_t device,ScopedFootDraw& draw) {
  if(!active) return;
  u32 a,b,stride;
  if(!SvrStreamInfo(device,0,a,b,stride) || stride!=56) return;
  auto vb=a&0x1ffffffcu, size=b&0x03fffffcu;
  if(!vb || size<stride || vb+size>0x20000000) return;
  auto v=REX_KERNEL_MEMORY()->TranslatePhysical<const uint8_t*>(vb);
  auto dev=bd::mem::try_at<uint8_t>(device);
  if(!v || !dev) return;
  auto palette=dev+0x780+16*74;
  std::lock_guard guard(lock);
  if(!active) return;
  const Piece* piece=nullptr;
  float scale=0;
  for(const auto& candidate:pieces) {
    if(candidate.vertices!=size/stride) continue;
    auto s=Match(candidate,v);
    if(!s) continue;
    if(piece && (memcmp(candidate.groups,piece->groups,sizeof piece->groups) ||
                 memcmp(candidate.joint,piece->joint,sizeof piece->joint) ||
                 memcmp(candidate.toe,piece->toe,sizeof piece->toe))) return;
    piece=&candidate;
    scale=s;
  }
  if(!piece) return;
  int owner=editing?0:-1;
  if(!editing) {
    // Shared meshes can appear on both fighters. Compare skinned bind joints to live poses.
    for(int slot=0;slot<20;slot++) {
      if(!piece->joint[slot]) continue;
      unsigned joint=piece->joint[slot]-1;
      const auto& a=anchors[joint];
      auto mat=palette+48*slot;
      float distances[2]{};
      for(int role=0;role<2;role++) {
        float xyz[3];
        if(!JointPosition(fighters[role],joint,xyz)) return;
        for(int k=0;k<3;k++) {
          auto row=mat+16*k;
          float d=LoadScalar(row+12)-xyz[k]+scale*(a.x*LoadScalar(row)+a.y*LoadScalar(row+4)+a.z*LoadScalar(row+8));
          distances[role]+=d*d;
        }
      }
      int role=FootOwner(distances);
      if(role<0) continue;
      if(owner!=-1 && owner!=role) return;
      owner=role;
    }
  }
  if(owner<0) return;
  auto epoch=FootEpoch();
  bool ok=true;
  Ufc3FootPatchV1 patches[2]{};
  bool changed[2]{};
  for(int side=0;side<2;side++) {
    if(piece->foot[side]<0) continue;
    auto& frame=frames[owner][side];
    // CAF wraps and skin have different bounds. Keep the main skin's hinge for both.
    if(piece->frame[side].unitsPerMm && piece->vertices>=primary[owner][side]) {
      primary[owner][side]=piece->vertices;
      frame=piece->frame[side];
      for(int k=0;k<3;k++) {frame.heel[k]*=scale;frame.toeBase[k]*=scale;}
    }
  }
  uint32_t mask=0;
  ufc3_mod::provider.VisitProportions([&](const auto& api) {
    if(piece->body && api.body) {
      Ufc3BodyPatchV1 body;
      mask=api.body->patch(epoch,owner,scale,piece->groups,&body);
      for(int i=0;i<20;i++) if(mask&(1u<<i))
        if(!draw.AddMatrix(palette,i,body.matrix[i])) ok=false;
    }
    for(int side=0;side<2;side++) if(piece->foot[side]>=0 && frames[owner][side].unitsPerMm) {
      auto& frame=frames[owner][side];
      changed[side]=api.patch(epoch,owner,&frame,&patches[side])!=0;
      if(changed[side] && !draw.Add(palette,piece->foot[side],piece->toe[side],frame.toeBase,patches[side]))
        ok=false;
    }
  });
  if(!ok || (piece->foot[0]>=0 && piece->foot[1]>=0 && changed[0]!=changed[1])) return;
  if(mask || changed[0] || changed[1]) draw.Apply(Trace()?CheckRestore:nullptr);
  if(!Trace()) return;
  if(mask && !bodyTraced[owner]) {
    for(int i=0;i<20;i++) if((mask&(1u<<i)) && draw.Changed(palette+48*i)) {
      REXLOG_INFO("[body] draw {} {} {} changed",epoch,owner,fighters[owner].id);
      bodyTraced[owner]=true;
      break;
    }
  }
  for(int side=0;side<2;side++) if(piece->foot[side]>=0) {
    auto& actor=fighters[owner];
    auto mark=[&](unsigned mask,const char* part) {
      int slot=mask==2?piece->toe[side]:piece->foot[side];
      bool delta=draw.Changed(palette+48*slot);
      if(delta) mask<<=4;
      if(traced[owner][side]&mask) return;
      traced[owner][side]|=mask;
      if(delta && mask==16) {
        auto& frame=frames[owner][side];
        auto factor=[](const float m[3][4],const float* axis) {
          float norm=0;
          for(int i=0;i<3;i++) {
            float x=m[i][0]*axis[0]+m[i][1]*axis[1]+m[i][2]*axis[2];
            norm+=x*x;
          }
          return std::sqrt(norm);
        };
        auto& p=patches[side];
        float length=factor(p.foot,frame.forward);
        REXLOG_INFO("[foot] factors {} {:.3f} {:.3f} {:.3f}",actor.id,length,
                    factor(p.foot,frame.lateral),factor(p.toe,frame.forward)/length);
      }
      REXLOG_INFO("[foot] draw {} {} {} {} {} {} vb {:08X} n{} changed {}",epoch,owner,actor.id,
                  side?"R":"L",part,actor.instance,vb,piece->vertices,delta);
    };
    if(piece->toe[side]<0) mark(4,"seam");
    else {mark(1,"foot");mark(2,"toe");}
  }
}
}
