#include "direct_fight_spec.h"

#include <cassert>
#include <string>

using ufc3_direct::Parse;
using ufc3_direct::IsCaf;
using ufc3_direct::Matches;
static_assert(!IsCaf(1199) && IsCaf(1200) && IsCaf(1239) && !IsCaf(1240));

void test_parse() {
  auto s = Parse("red:1,blue:2");
  assert(s && s->red == 1 && s->blue == 2 && s->cls == 0 && !s->pride);
  s = Parse("class:mw,blue:2,rules:pride,red:1");
  assert(s && s->red == 1 && s->blue == 2 && s->cls == 2 && s->pride);
  for (auto input : {"", "red:1", "blue:2", "red:0,blue:1", "red:-1,blue:2", "red:3x,blue:2",
                     "red:1,blue:2,red:3", "red:1,blue:1", "red:21474837,blue:1", "red:99999999999,blue:1",
                     "red:1,blue:2,", "red:1,blue:2,rules:foo", "red:1,blue:2,class:light", "red:1,blue:2,x:0"})
    assert(!Parse(input));
  for (auto name : {"lhw", "fw", "bw"}) {
    auto text = std::string("red:1,blue:2,class:") + name;
    assert(Parse(text + ",rules:ufc"));
    assert(!Parse(text + ",rules:pride"));
  }
}

void test_pad() {
  auto check = [](std::string suffix, int red, int blue) {
    auto s = Parse("red:1,blue:2" + suffix);
    assert(s && s->red_pad == red && s->blue_pad == blue);
  };
  check("", -1, -1);
  check(",pad:none", -1, -1);
  check(",pad:red", 0, -1);
  check(",pad:blue", -1, 0);
  check(",pad:both", 0, 1);
  assert(!Parse("red:1,blue:2,pad:"));
  assert(!Parse("red:1,blue:2,pad:bad"));
  assert(!Parse("red:1,blue:2,pad:blue,pad:red"));
}

int main() {
  constexpr ufc3_direct::Candidate rows[] = {{1, 0}, {2, 0}, {2, 0}, {4, 1}, {4, 0}};
  assert(ufc3_direct::UniquePick(rows, 1, 0));
  assert(!ufc3_direct::UniquePick(rows, 1, 1));
  assert(!ufc3_direct::UniquePick(rows, 2, 0));
  assert(!ufc3_direct::UniquePick(rows, 3, 0));
  assert(!ufc3_direct::UniquePick(rows, 4, 0));
  assert(!ufc3_direct::UniquePick(rows, 4, 1));
  auto s = Parse("red:301,blue:303,rules:pride,class:hw,pad:none");
  assert(s && !s->practice && Matches(*s, 301, 303, -1, -1));
  assert(!Matches(*s, 303, 301, -1, -1) && !Matches(*s, 301, 303, 0, -1));
  assert(Parse("red:301,blue:1200,rules:pride,class:hw,pad:none"));
  assert(Parse("red:1239,blue:301,class:hw,rules:ufc,pad:red"));
  assert(Parse("red:1200,blue:1201,rules:pride,class:mw,pad:blue"));
  assert(!Parse("red:1240,blue:301,rules:ufc,class:hw,pad:none"));
  assert(!Parse("red:301,blue:1200,rules:pride,rules:ufc"));
  assert(!Parse("red:301,blue:1200,class:hw,class:mw"));
  s = Parse("class:lhw,blue:2,red:1,rules:ufc,pad:both");
  assert(s && Matches(*s, 1, 2, 0, 1));
  assert(!Matches(*s, 1, 2, 1, 0));
  s->SwapCorners();
  assert(Matches(*s, 2, 1, 1, 0) && !Matches(*s, 2, 1, 0, 1));
  assert(Parse("red:301,blue:1200,rules:pride,class:hw,pad:none,mode:practice"));
  s = Parse("mode:practice,red:301,blue:1200,pad:blue");
  assert(s && s->practice && Matches(*s, 301, 1200, -1, 0));
  s = Parse("mode:exhibition,red:301,blue:303");
  assert(s && !s->practice);
  assert(!Parse("red:301,blue:303,mode:career"));
  assert(!Parse("red:301,blue:303,mode:practice,mode:exhibition"));
  test_parse();
  test_pad();
}
