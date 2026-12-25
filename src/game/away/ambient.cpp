// SPDX-License-Identifier: GPL-3.0-or-later
// Tables read out of 0x3b486 and 0x3b3d4 (table 0x1597e4).
#include "afu/away/ambient.h"

#include <cstdio>

namespace afu::away {

SoundBed ambient_sound(int sector, int screen, bool object_40603_active) {
  auto bed = [](const char* f, int v, int from) { return SoundBed{f, v, from}; };
  switch (sector) {
    case 2:
      if (screen == 1 || screen == 2) return bed("adamb01.rac", 0x1fff, 0xab40);
      if (screen == 3) return bed("adamb03.rac", 0x1999, 0xae80);
      if (screen >= 4 && screen <= 7) return bed("adamb04.rac", 0x1fff, 0xcbc0);
      if (screen >= 8 && screen <= 10) return bed("adamb08.rac", 0x1999, 0xa1c0);
      if (screen == 12) return bed("adamb08.rac", 0x1999, 0xa1c0);
      return bed("adamb11.rac", 0x1999, 0xab40);
    case 3:
      switch (screen) {
        case 3: case 10: return bed("zootree.rac", 0x3000, 0x548e);
        case 4: return bed("zoolab.rac", 0x3000, 0x5b9c);
        case 6: return bed("zoodesrt.rac", 0x3000, 0x8b82);
        case 7: return bed("zooswamp.rac", 0x3000, 0x5c08);
        case 8: return bed("zoosulfr.rac", 0x3000, 0x419c);
        case 16: return bed("powersta.rac", 0x3000, 0xad80);
        default: return bed("zoobirds.rac", 0x3000, 0x1b1ee);
      }
    case 4:
      switch (screen) {
        case 1: case 5: case 10: case 11: return bed("lbctrfar.rac", 0x3fff, 0x4e9c);
        case 2: case 3: case 4: return bed("lbbigfar.rac", 0x3fff, 0x3160);
        case 6: return object_40603_active ? bed("probroom.rac", 0x3fff, 0x5a00) : bed("lbbignr.rac", 0x3fff, 0x4ebc);
        default: return bed("lbctnear.rac", 0x3fff, 0x4896);
      }
    case 5:
      switch (screen) {
        case 0: case 1: return bed("s5amb01.rac", 0x1fff, 0xa7c0);
        case 2: return bed("s5amb03.rac", 0x1fff, 0xeb80);
        case 3: return bed("s5amb04.rac", 0x1fff, 0xb778);
        case 4: return bed("s5amb05.rac", 0x1fff, 0x9a00);
        case 5: return bed("s5amb06.rac", 0x1fff, 0xb0c0);
        case 6: return bed("s5amb07.rac", 0x1fff, 0xb980);
        default: return bed("s5amb08.rac", 0x1fff, 0x13388);
      }
    case 6:
      switch (screen) {
        case 1: return bed("udamb01.rac", 0x2fff, 0x4c00);
        case 2: return bed("udamb02.rac", 0x2fff, 0x6c32);
        case 6: return bed("udamb06.rac", 0x2fff, 0x7a40);
        case 9: return bed("udamb09.rac", 0x2fff, 0x62c0);
        case 12: return bed("udamb12.rac", 0x2fff, 0x5c80);
        default: return bed("h3amb01.rac", 0x2fff, 0x162b0);
      }
    case 7: return bed("h3amb01.rac", 0x3fff, 0x162b0);
    default: return {};
  }
}

SoundBed mission_music(int sector, unsigned r) {
  struct Range { const char* format; int low, high; };
  static const Range kRanges[] = {{"", 0, 0}, {"adint%02d.rac", 1, 4}, {"zoint%02d.rac", 1, 6}, {"lbint%02d.rac", 1, 3},
                                  {"s5int%02d.rac", 1, 4}, {"udint%02d.rac", 1, 2}, {"h3int%02d.rac", 1, 2}};
  if (sector < 1 || sector > 7 || sector == 1) return {};
  const Range& g = kRanges[sector - 1];
  char name[32];
  std::snprintf(name, sizeof name, g.format, g.low + int(r % unsigned(g.high - g.low + 1)));
  return {name, 0x3fff};
}

}  // namespace afu::away
