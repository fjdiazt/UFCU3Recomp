#include "direct_fight_spec.h"
#include <cassert>
#include <string>
using namespace ufc3_direct;
int main() {
  auto s = Parse("red:301,blue:303,rules:pride,class:hw,pad:none");
  assert(s && s->red == 301 && s->blue == 303);
  for (auto bad : {"red:1,blue:1", "red:1", "red:1200,blue:2",
                   "red:1,blue:2,pad:red", "red:1,blue:2,class:lhw",
                   "red:1,blue:2,rules:ufc", "red:1,blue:2,red:3",
                   "red:0,blue:1", "red:1x,blue:2", "red:1,blue:2,pad:none,pad:none"})
    assert(!Parse(bad));
  for (auto ids : {"red:301,blue:301", "red:1200,blue:303", "red:301,blue:0",
                   "red:301,blue:303,red:302", "red:1x,blue:303", "red:301,blue:9999999999999"})
    assert(!Parse(std::string(ids) + ",rules:pride,class:hw,pad:none"));
  assert(Matches(*s, 301, 303, -1, -1));
  assert(!Matches(*s, 303, 301, -1, -1) && !Matches(*s, 301, 303, 0, -1));
  Candidate rows[] = {{301,0},{303,0},{1,1},{1,0}};
  assert(UniquePick(rows,301,0) && !UniquePick(rows,301,1));
  assert(!UniquePick(rows,1,0) && !UniquePick(rows,999,0));
}
