#include "mod_fight.h"
#include <cassert>
#include <thread>
#include <cstdio>
using namespace ufc3_mod;

void SameFrameTwoProviders(SampleData sample) {
  static int calls;
  static uint32_t generation;
  static double other;
  Ufc3ControlsV1 tables[2]{};
  tables[0].round_elapsed = [](uint32_t g,uint32_t,double raw){
    assert(raw==100); ++calls; generation=g; return 80.;
  };
  tables[1].round_elapsed = [](uint32_t g,uint32_t,double raw){
    assert(raw==100); ++calls; generation=g; return other;
  };
  tables[0].hold_submission = [](uint32_t g){ assert(g==generation); return 1; };
  tables[1].hold_submission = [](uint32_t g){ assert(g==generation); return 0; };
  tables[0].block_loss = [](uint32_t,uint32_t,uint32_t){return 1;};
  tables[1].block_loss = [](uint32_t,uint32_t,uint32_t){return 0;};
  Fight state;
  for (double proposal : {70.,70.,-1.,101.,double(NAN)}) {
    calls=0;
    other=proposal;
    state.Begin();
    sample.clock=99; state.Update(sample);
    sample.clock=100; state.Update(sample,tables);
    assert(calls==2 && state.Holding()==generation && generation);
    assert(state.Holding(50)==generation && state.Holding(60)==generation);
    assert(state.Clock(77,sample.round,100)==(other==70?70:80));
    assert(FilterAll(8,2,1,generation,tables)==10);
    std::swap(tables[0],tables[1]);
  }
}

void TransitionDefense() {
  Ufc3ControlsV1 plugins[2]{};
  assert(!BlockTransition(7,0,210,210,plugins));
  plugins[1].block_transition=[](uint32_t gen,uint32_t defender) {
    assert(gen == 7);
    return defender == 0 ? 1 : 2;
  };
  assert(BlockTransition(7,0,210,210,plugins));
  assert(BlockTransition(7,0,106,106,plugins));
  assert(!BlockTransition(7,1,210,210,plugins));
  assert(!BlockTransition(7,0,1,1,plugins));
  assert(!BlockTransition(7,0,106,210,plugins));
  assert(!BlockTransition(0,0,106,106,plugins));
  assert(!BlockTransition(7,2,106,106,plugins));
}

void RefereeStandup(SampleData sample) {
  assert(BothGrounded(200,253) && BothGrounded(236,236));
  assert(!BothGrounded(199,200) && !BothGrounded(253,254) && !BothGrounded(106,106));
  Fight state;
  Ufc3ControlsV1 plugins[2]{};
  plugins[1].prevent_standup=[](uint32_t gen)->int32_t { return gen==1 ? 1 : 2; };
  auto tick=[&]{ ++sample.clock; state.Update(sample,plugins); };
  state.Begin();
  tick();
  assert(!state.PreventStandup(sample.match));
  tick();
  assert(state.PreventStandup(sample.match) && !state.PreventStandup(sample.match+1));
  assert(!state.Holding() && !state.Holding(50) && !state.Holding(60));
  sample.paused=true;
  tick();
  assert(!state.PreventStandup(sample.match));
  sample.paused=false;
  tick();
  assert(state.PreventStandup(sample.match));
  state.Begin();
  tick(); tick();
  assert(!state.PreventStandup(sample.match));
}

void SubmissionHud(SampleData sample) {
  Fight state;
  static bool hidden;
  Ufc3ControlsV1 controls[1]{};
  controls[0].submission_input=[](uint32_t,uint32_t,uint32_t pressed)->int32_t {
    if (pressed & 2) hidden = !hidden;
    return UFC3_SUB_OFF;
  };
  controls[0].hold_submission=[](uint32_t)->int32_t { return hidden ? UFC3_SUB_HIDE_HUD : 0; };
  auto tick=[&]{ ++sample.clock; state.Update(sample,controls); };
  state.Begin();
  tick(); tick();
  assert(state.Pad(2)==2);
  sample.wheel=1000;
  tick();
  assert(!state.Pad(2));
  tick();
  assert(!state.HideSubmissionHud()); // Held on entry.
  state.Pad(0);
  assert(state.Pad(0xf302)==0xf300);
  tick();
  assert(state.HideSubmissionHud() && !state.Holding() && !state.Holding(50) && !state.Holding(60));
  state.Pad(2);
  tick();
  assert(state.HideSubmissionHud());
  state.Pad(0);
  state.Pad(2);
  tick();
  assert(!state.HideSubmissionHud());
  hidden=true;
  sample.wheel=0;
  tick();
  assert(!state.HideSubmissionHud() && state.Pad(2)==2);
  sample.wheel=1000;
  ++sample.clock;
  state.Update(sample,nullptr,[](uint32_t)->int32_t {return 1;});
  assert(!state.HideSubmissionHud() && state.Pad(2)==2);
}

void SubmissionInput(SampleData sample) {
  Fight state;
  Ufc3ControlsV1 controls[1]{};
  controls[0].submission_input=[](uint32_t,uint32_t held,uint32_t pressed)->int32_t {
    if (pressed & 0x1000) return UFC3_SUB_FINISH;
    if (pressed & 0x2000) return UFC3_SUB_CANCEL;
    if (pressed & 0x4000) return UFC3_SUB_REVERSE;
    return held & 0x100 ? UFC3_SUB_P1 : UFC3_SUB_IDLE;
  };
  auto tick=[&]{ ++sample.clock; state.Update(sample,controls); };
  state.Begin();
  tick(); tick();
  const auto gen=state.Snapshot().generation;
  assert(state.Pad(0x1000)==0x1000);
  sample.wheel=1000;
  tick();
  assert(!state.Pad(0x1000));
  tick();
  assert(!state.TakeStep(1000,gen).action);
  assert(state.Pad(0x180)==0x80); // RS click passes through.
  tick();
  assert(state.Holding(50) && state.Holding(60) && !state.Holding());
  assert(!state.TakeStep(999,gen).action && !state.TakeStep(1000,gen+1).action);
  auto step=state.TakeStep(1000,gen);
  assert(step.action==UFC3_SUB_P1 && step.ticks==1);
  assert(!state.TakeStep(1000,gen).action);
  tick();
  assert(state.TakeStep(1000,gen).action==UFC3_SUB_P1);
  state.Pad(0);
  tick();
  assert(!state.Holding(50) && !state.Holding(60));
  state.ClearMenuInput();
  tick();
  state.Pad(0x2000);
  tick();
  assert(!state.TakeStep(1000,gen).action);
  state.Pad(0);
  state.Pad(0x2000);
  tick();
  assert(state.TakeStep(1000,gen).action==UFC3_SUB_CANCEL);
  state.Pad(0);
  state.Pad(0x4000); state.Pad(0);
  tick();
  assert(state.TakeStep(1000,gen).action==UFC3_SUB_REVERSE);
  assert(state.Escape(1000,gen)==UFC3_SUB_REVERSE);
  state.Pad(0x1000);
  sample.wheel=2000;
  tick();
  assert(!state.Escape(2000,gen) && !state.TakeStep(2000,gen).action);
  state.Pad(0); state.Pad(0x1000);
  sample.paused=true;
  tick();
  sample.paused=false;
  tick();
  assert(!state.TakeStep(2000,gen).action);
  sample.wheel=0;
  tick();
  assert(state.Pad(0xf300)==0xf300);
}

int main() {
  Fight state;
  SampleData input{.match=77, .fighter={50,60}, .mode=3, .phase=-1, .clock=1};
  for (int i=0; i<2; ++i) {
    auto& st=input.stats[i];
    st.stamina=50+i; st.cap=100;
    for (int z=0; z<7; ++z) { st.current[z]=70+i; st.maximum[z]=90; }
  }
  SameFrameTwoProviders(input);
  RefereeStandup(input);
  TransitionDefense();
  SubmissionHud(input);
  SubmissionInput(input);
  static int flags;
  Ufc3ControlsV1 split[2]{};
  split[0].hold_submission=[](uint32_t){return flags;};
  split[1].hold_submission=[](uint32_t){return 0;};
  state.Begin();
  state.Update(input);
  for (flags=0;flags<=14;flags+=2) {
    ++input.clock;
    state.Update(input,split);
    assert(bool(state.Holding())==bool(flags & UFC3_SUB_TIME));
    assert(bool(state.Holding(50))==bool(flags & UFC3_SUB_PROTECT_P1));
    assert(bool(state.Holding(60))==bool(flags & UFC3_SUB_PROTECT_P2));
    assert(!state.Holding(99));
  }
  flags=UFC3_SUB_PROTECT_P1;
  split[1].hold_submission=[](uint32_t)->int32_t{return UFC3_SUB_PROTECT_P2;};
  ++input.clock;
  state.Update(input,split);
  assert(!state.Holding() && state.Holding(50) && state.Holding(60));
  input.clock=1;
  state.Begin();
  state.Update(input);
  assert(!state.Snapshot().live);
  input.clock++;
  state.Update(input);
  auto first=state.Snapshot();
  assert(first.live && first.corner[0].stamina==51 && first.corner[1].current[2]==70);
  assert(state.Eligible(77,60,2) && !state.Eligible(77,50,2));
  input.paused=true;
  state.Update(input);
  assert(!state.Snapshot().live && first.generation==state.Snapshot().generation);
  input.paused=false;
  input.round=1;
  input.clock=0;
  state.Update(input);
  input.clock++;
  state.Update(input);
  assert(state.Snapshot().live && first.generation==state.Snapshot().generation);
  state.Begin();
  state.Update(input);
  input.clock++;
  state.Update(input);
  assert(first.generation!=state.Snapshot().generation);
  auto reject=[&](SampleData sample) {
    state.Begin(); state.Update(sample); sample.clock++; state.Update(sample);
    assert(!state.Snapshot().live && !state.Eligible(77,60,2));
  };
  for(int mode : {-1,0,4,5,10,17}) { auto bad=input; bad.mode=mode; reject(bad); }
  for(int phase : {0,201,10000}) { auto bad=input; bad.phase=phase; reject(bad); }
  auto bad=input; bad.stats[0].cap=NAN; reject(bad);
  bad=input; bad.stats[1].current[1]=91; reject(bad);
  bad=input; bad.fighter[1]=0; reject(bad);
  // A stale result during setup must not disable a fresh fight.
  state.Begin();
  state.Update(input);
  bad=input; bad.ended=true;
  state.Update(bad);
  state.Update(input); input.clock++; state.Update(input);
  assert(state.Snapshot().live);
  bad=input; bad.ended=true; bad.clock++;
  state.Update(bad);
  assert(!state.Snapshot().generation && !state.Eligible(77,60,2));
  input.clock+=2; state.Update(input);
  assert(!state.Snapshot().generation);
  state.Begin(); state.Update(input); input.clock++; state.Update(input);
  bad=input; bad.fighter[1]++; bad.clock++; state.Update(bad);
  assert(!state.Snapshot().generation);
  state.Begin(); state.Update(input);
  std::atomic<bool> done{};
  std::thread reader([&]{
    while(!done) {
      auto view=state.Snapshot();
      assert(view.corner[0].stamina == view.corner[1].stamina+1);
    }
  });
  for(int i=0;i<2000;i++) {
    input.clock++;
    input.stats[0].stamina=i%80;
    input.stats[1].stamina=i%80+1;
    state.Update(input);
  }
  done=true; reader.join();
  auto block=[](uint32_t g,uint32_t role,uint32_t r)->int32_t {return g==41 && role==0 && r==1;};
  assert(Filter(1,2,1,41,block)==3);
  assert(Filter(1,1,1,41,block)==1);
  assert(Filter(0,2,0,41,block)==0);
  assert(Filter(0,2,1,42,block)==0);
  assert(Filter(8,3,1,41,block)==8);
  auto cap=[](uint32_t,uint32_t,uint32_t r){return int32_t(r==8);};
  assert(Filter(8,2,8,41,cap)==10 && Filter(8,2,0,41,cap)==8);
  assert(Filter(8,2,9,41,[](uint32_t,uint32_t,uint32_t){return 1;})==8);
  assert(Filter(8,2,1,41,nullptr)==8);
  assert(Filter(8,2,1,41,[](uint32_t,uint32_t,uint32_t){return 2;})==8);
  assert(Adjusted(100, 80)==80 && Adjusted(100, NAN)==100);
  assert(Adjusted(100, 101)==100 && Adjusted(100,-1)==100);
  assert(Unresolved(37,6) && !Unresolved(100,6) && !Unresolved(-100,6));
  assert(!Unresolved(37,0) && !Unresolved(37,NAN));
  state.Begin();
  state.Update(input);
  input.clock=300000;
  state.Update(input, [](uint32_t,uint32_t,double t){return t-100;});
  assert(state.Clock(77,input.round,300000)==299900);
  assert(state.Clock(77,input.round+1,300000)==300000);
  bad=input;
  bad.stats[0].stamina=NAN;
  ++bad.clock;
  state.Update(bad, [](uint32_t,uint32_t,double){return 299900.;});
  assert(!state.Snapshot().generation && !state.Eligible(77,60,2));
  assert(state.Clock(77,input.round,300001)==299900);
  input.clock=bad.clock;
  static unsigned calls;
  auto hold=[](uint32_t)->int32_t { ++calls; return 1; };
  ++input.clock;
  state.Update(input,nullptr,hold);
  assert(state.Holding() && state.Holding() && calls==1);
  input.paused=true;
  state.Update(input,nullptr,hold);
  assert(!state.Holding() && calls==1);
  input.paused=false;
  ++input.clock;
  state.Update(input,nullptr,hold);
  assert(state.Holding() && calls==2);
  state.Begin();
  assert(!state.Holding() && state.Clock(77,input.round,300000)==300000);
  puts("fight lifecycle, snapshots and filters passed");
}
