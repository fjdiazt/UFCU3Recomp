#pragma once
// Included from mod_hooks.h after decoding the offline match.
namespace bd::gpu {
using ufc3_quick::L32;
using ufc3_mod::Range;

static std::atomic<uint32_t> loaded_slot, saved_slot;
void NoteCafPackage(std::string_view package,bool writing) {
  constexpr std::string_view prefix="UFC2012_CAF_";
  if(!package.starts_with(prefix) || package.size()!=prefix.size()+3) return;
  uint32_t slot=0;
  for(char c:package.substr(prefix.size())) {
    if(c<'0' || c>'9') return;
    slot=10*slot+c-'0';
  }
  (writing?saved_slot:loaded_slot)=slot>=1 && slot<=40 ? slot+1199 : 0;
}

bool IdentifyCaf(const std::filesystem::path& profile,Ufc3ShapeKeyV1& key) {
  if(key.id<1200 || key.id>1239) return key.id!=0;
  auto file=profile/fmt::format("UFC2012_CAF_{:03}",key.id-1199)/"CAFPRM.DAT";
  std::error_code ec;
  if(std::filesystem::file_size(file,ec)!=200688 || ec) return false;
  std::ifstream in(file,std::ios::binary);
  uint8_t stamp[8];
  if(!in.seekg(0x88).read((char*)stamp,8) || stamp[0]!=1 || stamp[1]<0xc0) return false;
  // Save As copies CAFPRM, while CAFLIST records the new slot's own creation time.
  auto list=profile/"UFC2012_SYSTEM_DATA"/"CAFLIST.DAT";
  if(std::filesystem::file_size(list,ec)!=354672 || ec) return false;
  std::ifstream index(list,std::ios::binary);
  unsigned slot=key.id-1200;
  uint8_t created[8];
  if(index.seekg(64+slot).get()!=0 ||
     !index.seekg(8720+8864*slot).read((char*)created,8) || created[0]!=1 || created[1]<0xc0) return false;
  return ufc3_save::Sha256({{stamp,8},{created,8}},key.occupant);
}

void PublishFeet(uint32_t context,FootActor* actors) {
  static std::atomic<uint32_t> serial;
  Ufc3RosterV1 roster{};
  auto* ks=rex::Runtime::instance()->kernel_state();
  if(!actors || !ks || !ks->user_profile()) { SetFootRoster({},nullptr); return; }
  auto root=ufc3_paths::UserDataRoot();
  roster.userRoot=root.c_str();
  roster.xuid=ks->user_profile()->xuid();
  roster.context=context;
  roster.generation=++serial;
  auto profile=root/fmt::format("{:016X}",roster.xuid)/fmt::format("{:08X}",ks->title_id())/"00000001";
  for(unsigned i=0;i<(context==UFC3_SHAPE_FIGHT?2:1);i++) {
    roster.keys[i].id=actors[i].id;
    if(context==UFC3_SHAPE_DRAFT || IdentifyCaf(profile,roster.keys[i])) roster.availableMask|=1u<<i;
  }
  SetFootRoster(roster,actors);
}

void ObserveEditor(uint8_t* base) {
  static uint32_t last, vt;
  static bool editor,draft;
  auto flow=L32(base,ufc3_quick::kFlowPtr);
  auto scene=Range(base,flow,20)?L32(base,flow+16):0;
  if(!Range(base,scene,200)) return;
  auto table=L32(base,scene);
  if(last==scene && vt==table) return;
  last=scene;
  vt=table;
  auto name=ufc3_quick::SceneName(base,scene);
  if(name.empty()) return;
  if(name=="CAF_TOP" || name=="CAF_LOAD" || !name.starts_with("CAF_")) {
    loaded_slot=0;
    auto saved=saved_slot.exchange(0);
    if(editor && draft && saved && name=="CAF_TOP") {
      FootActor created[2]{{saved,scene}};
      PublishFeet(UFC3_SHAPE_EDITOR,created);
    }
    if(editor) PublishFeet(0,nullptr);
    editor=false;
  } else if(!editor && name=="CAF_TRANSITION" &&
            rex::cvar::GetFlagByName("ufc3_online_mode")!="true") {
    FootActor actors[2]{};
    saved_slot=0;
    actors[0].id=loaded_slot.exchange(0);
    draft=!actors[0].id;
    actors[0].instance=scene;
    PublishFeet(actors[0].id?UFC3_SHAPE_EDITOR:UFC3_SHAPE_DRAFT,actors);
    editor=true;
  }
}

void ObserveRoster(uint8_t* base,uint32_t serial) {
  static uint32_t previous;
  FootActor actors[2]{};
  if(previous==serial) return;
  previous=serial;
  auto sample=ufc3_mod::Decode(base);
  if(!serial || !sample.match) {PublishFeet(0,nullptr);return;}
  for(unsigned role=0;role<2;role++) {
    auto side=1-role;
    auto ch=sample.fighter[side];
    auto id=L32(base,ch+1644)/100;
    auto count=L32(base,ch+188), names=L32(base,ch+184), pose=L32(base,ch+180);
    if(!id || id!=L32(base,ufc3_quick::kSettings+side*ufc3_quick::kCorner)/100 ||
       count>512 || !Range(base,names,80*count) || !Range(base,pose,64*count)) {
      PublishFeet(0,nullptr);
      return;
    }
    actors[role]={id,ch};
    for(unsigned j=0;j<count;j++) for(int foot=0;foot<2;foot++)
      if(!memcmp(base+names+j*80,foot?"Bip R Foot":"Bip L Foot",11))
        actors[role].ankle[foot]=pose+j*64+48;
  }
  PublishFeet(UFC3_SHAPE_FIGHT,actors);
}

bool FootPosition(const FootActor& actor,unsigned side,float out[3]) {
  auto base=REX_KERNEL_MEMORY()->virtual_membase();
  auto ch=actor.instance;
  auto a=actor.ankle[side];
  if(!a || !Range(base,ch,1648) || L32(base,ch+1644)/100!=actor.id ||
     a-L32(base,ch+180)>=64*512 || !Range(base,a,12)) return false;
  for(int k=0;k<3;k++) out[k]=std::bit_cast<float>(L32(base,a+4*k));
  return true;
}
}
