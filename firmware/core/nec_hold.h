#pragma once
// A held key as NEC (remote and dock): the frame, then repeat codes every 108 ms - what a real remote sends while a
// key is down, so the TV sees one long press (e.g. OK held = options), not many presses. About 1.2 s of timings in
// microseconds (+ = light on, - = off), for a 38 kHz transmit.
#include <cstdint>
#include <vector>
namespace noirnec {
static const int HOLD = 200;   // "repeats" value that means a held key (an older dock clamps it: the frame 11 times)
inline std::vector<int32_t> hold_timings(int address, int cmd, int repeat_codes = 10) {
  std::vector<int32_t> t{9000, -4500};
  const uint32_t bits = (uint32_t) (address & 0xFF) | (uint32_t) (~address & 0xFF) << 8 | (uint32_t) (cmd & 0xFF) << 16 |
                        (uint32_t) (~cmd & 0xFF) << 24;
  int32_t len = 13500;
  for (int i = 0; i < 32; i++) {   // least significant bit first
    const int32_t sp = (bits >> i) & 1 ? 1690 : 560;
    t.push_back(560);
    t.push_back(-sp);
    len += 560 + sp;
  }
  t.push_back(560);
  len += 560;
  t.push_back(-(108000 - len));
  for (int r = 0; r < repeat_codes; r++) {   // 9 ms on, 2.25 ms off, 560 us on, quiet until 108 ms
    t.push_back(9000);
    t.push_back(-2250);
    t.push_back(560);
    t.push_back(r + 1 < repeat_codes ? -(108000 - 11810) : -1000);
  }
  return t;
}
}  // namespace noirnec
