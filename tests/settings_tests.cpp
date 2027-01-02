// SPDX-License-Identifier: GPL-3.0-or-later
// The drawing settings as openafu.ini keeps them.
#include "display.h"
#include "loading_screen.h"

#include <algorithm>
#include <cstdio>

// display.cpp shows this while models load; the settings need neither it nor its lettering.
std::vector<std::uint32_t> afu::platform::loading_picture(int, int, const std::string&, const std::string&) { return {}; }

using afu::platform::GraphicsSettings;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++failures; } } while (0)

static bool has(const GraphicsSettings& s, const char* line) {
  const auto lines = s.lines();
  return std::find(lines.begin(), lines.end(), line) != lines.end();
}

int main() {
  GraphicsSettings s;
  CHECK(s.upscaling == 0 && s.crt == 0);
  CHECK(s.lines().size() == 2);  // defaults are not written
  const char* up[] = {"upscaling=off", "upscaling=lanczos", "upscaling=xbr"};
  const char* crt[] = {"crt=off", "crt=soft", "crt=strong"};
  for (int i = 0; i < 3; ++i) {
    CHECK(GraphicsSettings::is_setting(up[i]) && GraphicsSettings::is_setting(crt[i]));
    CHECK(s.read_line(up[i]) && s.upscaling == i);
    CHECK(s.read_line(crt[i]) && s.crt == i);
    CHECK(has(s, up[i]) == (i > 0) && has(s, crt[i]) == (i > 0));
    GraphicsSettings again;
    for (const auto& l : s.lines()) again.read_line(l);
    again.after_reading();
    CHECK(again.lines() == s.lines());
  }
  CHECK(s.read_line("upscaling=XBR\r") && s.upscaling == 2);
  CHECK(s.read_line("upscaling=nonsense") && s.upscaling == 0);
  CHECK(s.smooth_loops && s.read_line("smoothloops=off") && !s.smooth_loops && has(s, "smoothloops=off"));
  s.reset_enhancements();
  CHECK(s.smooth_loops);
  CHECK(!s.pixel_effects && s.read_line("pixeleffects=on") && s.pixel_effects && has(s, "pixeleffects=on"));
  s.reset_enhancements();
  CHECK(!s.pixel_effects);
  CHECK(!s.pixel_3d && s.read_line("pixel3d=on") && s.pixel_3d && has(s, "pixel3d=on"));
  s.reset_enhancements();
  CHECK(!s.pixel_3d);
  CHECK(s.transporter_sounds && s.read_line("transportersounds=off") && !s.transporter_sounds && has(s, "transportersounds=off"));
  CHECK(GraphicsSettings::is_setting("transportersounds=off"));
  s.reset_enhancements();
  CHECK(s.transporter_sounds);
  CHECK(!s.hide_panels && s.read_line("hidepanels=on") && s.hide_panels && has(s, "hidepanels=on"));
  CHECK(GraphicsSettings::is_setting("hidepanels=on"));
  s.reset_enhancements();
  CHECK(!s.hide_panels);
  CHECK(s.new_cutscenes && s.read_line("newcutscenes=off") && !s.new_cutscenes && has(s, "newcutscenes=off"));
  s.reset_enhancements();
  CHECK(s.new_cutscenes);
  for (int lines : {1440, 1080, 720}) {
    const std::string l = "sceneresolution=" + std::to_string(lines);
    CHECK(GraphicsSettings::is_setting(l) && s.read_line(l) && s.scene_lines == lines && has(s, l.c_str()));
  }
  CHECK(s.read_line("sceneresolution=nonsense") && s.scene_lines == 0 && !has(s, "sceneresolution=full"));
  CHECK(s.upscaling == 0 && s.crt == 0);
  if (!failures) std::puts("settings: ok");
  return failures != 0;
}
