// Away-mission sound beds (objects/awayteam.cpp): the looping ambient sound of each screen
// (0x3b486, through 0x22828(name, loop 1, where it goes on from, volume)) and the music played when a mission starts
// (0x3b3d4: a random "%sint%02d.rac" of the world, once, then the ambient).
#pragma once
#include <cstdint>
#include <string>

namespace afu::away {

struct SoundBed {
  std::string file;   // empty: none
  int volume = 0;     // 0..0x7fff
  int loop_from = 0;  // the frame it repeats from (the start is a fade-in, heard once)
};

// 0x3b486 for world `sector`, screen `screen`. `object_40603_active`: world 4 screen 6 picks
// probroom.rac while object 0x40603 is active, else lbbignr.rac.
SoundBed ambient_sound(int sector, int screen, bool object_40603_active);
// 0x3b3d4: the mission music for world `sector` with the random number `r` (any non-negative value).
SoundBed mission_music(int sector, unsigned r);

}  // namespace afu::away
