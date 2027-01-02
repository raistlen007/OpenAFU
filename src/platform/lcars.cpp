// SPDX-License-Identifier: GPL-3.0-or-later
// See lcars.h.
#define STB_TRUETYPE_IMPLEMENTATION
#include "lcars.h"

#include <cstring>

namespace afu::platform::lcars {

std::vector<Toggle> enhancement_toggles(GraphicsSettings& settings) {
  GraphicsSettings* g = &settings;
  return {
      {"GENERAL", "3D RESOLUTION", [g] { return std::string(g->full_resolution ? "FULL" : "640 X 480"); },
       [g] { g->full_resolution = !g->full_resolution; },
       "Full: the 3D is drawn at your screen's own resolution, sharp at any window size. 640 x 480: drawn at "
       "the original's size and enlarged."},
      {"GENERAL", "SMOOTH EDGES", [g] { return g->antialiasing ? std::to_string(g->antialiasing) + "X" : std::string("OFF"); },
       [g] { g->antialiasing = g->antialiasing == 0 ? 4 : g->antialiasing == 4 ? 8 : 0; },
       "Smooths the stair-steps along the edges of ships and other 3D shapes (anti-aliasing). 8x is smoother "
       "still and asks more of the graphics card."},
      {"GENERAL", "STEADY MOTION", [g] { return std::string(g->subpixel ? "ON" : "OFF"); },
       [g] { g->subpixel = !g->subpixel; },
       "Shapes are placed exactly where they are, between pixels, so slow movement glides instead of stepping "
       "a pixel at a time. Off: corners on whole pixels, as the original."},
      {"GENERAL", "FULL COLOUR", [g] { return std::string(g->true_colour ? "ON" : "OFF"); },
       [g] { g->true_colour = !g->true_colour; },
       "Light, haze and see-through parts of the 3D are worked out in millions of colours instead of the "
       "original's 256. Enables texture smoothing and smooth lighting."},
      {"GENERAL", "SPRITE SCALING", [g] { return std::string(g->sprite_scaling ? "ON" : "OFF"); },
       [g] { g->sprite_scaling = !g->sprite_scaling; },
       "Keep distant characters and objects sharp on away missions by drawing the original sprites at your display resolution."},
      {"GENERAL", "TNG TRANSPORTER", [g] { return std::string(g->tng_transporter ? "ON" : "OFF"); },
       [g] { g->tng_transporter = !g->tng_transporter; },
       "Fine rays sweep down and dissolve into a silver shimmer that follows each figure as it fades. Off restores the original pixel dissolve."},
      {"GENERAL", "PIXEL-STYLE EFFECTS", [g] { return std::string(g->pixel_effects ? "ON" : "OFF"); },
       [g] { g->pixel_effects = !g->pixel_effects; },
       "The new transporter's light is drawn in the game's own 640 x 480 pixels, so it blends in with the original artwork.",
       [g] { return g->enhanced && g->tng_transporter; }},
      {"GENERAL", "PIXEL-STYLE 3D", [g] { return std::string(g->pixel_3d ? "ON" : "OFF"); },
       [g] { g->pixel_3d = !g->pixel_3d; },
       "Space combat, the new cutscenes, the viewscreen and the star maps are drawn in the game's own 640 x 480 pixels, "
       "so the new 3D blends in with the original artwork."},
      {"GENERAL", "UPSCALING", [g] { return std::string(g->upscaling == 1 ? "LANCZOS" : g->upscaling == 2 ? "XBR" : "OFF"); },
       [g] { g->upscaling = (g->upscaling + 1) % 3; },
       "How rooms, panels, dialogue and films are enlarged. Lanczos: smooth and natural. xBR: clean curves instead of "
       "stair-steps, like a drawing. Off: the original's square dots."},
      {"GENERAL", "CRT SCREEN", [g] { return std::string(g->crt == 1 ? "SOFT" : g->crt == 2 ? "STRONG" : "OFF"); },
       [g] { g->crt = (g->crt + 1) % 3; },
       "The look of a 1990s tube monitor: scan lines, coloured stripes and a soft glow. Works with every upscaling "
       "setting. Best on large windows."},
      {"GENERAL", "NEW CUTSCENES", [g] { return std::string(g->new_cutscenes ? "ON" : "OFF"); },
       [g] { g->new_cutscenes = !g->new_cutscenes; },
       "Films of the Enterprise that have been made anew are drawn live in 3D at your screen's full size, with the "
       "original sound. Off: the original films."},
      {"GENERAL", "SCENE RESOLUTION", [g] { return g->scene_lines ? std::to_string(g->scene_lines) : std::string("FULL"); },
       [g] { g->scene_lines = g->scene_lines == 0 ? 1440 : g->scene_lines == 1440 ? 1080 : g->scene_lines == 1080 ? 720 : 0; },
       "How many lines high the new cutscenes are drawn before they are enlarged to the screen. Fewer lines run smoother "
       "and ask less of the graphics card. Full: always your screen's own resolution.",
       [g] { return g->new_cutscenes; }},
      {"SPACE COMBAT", "PERSPECTIVE", [g] { return std::string(g->perspective ? "ON" : "OFF"); },
       [g] { g->perspective = !g->perspective; },
       "Hull textures and shading follow the ship's shape in depth, instead of sliding and bending as ships "
       "turn (the original's shortcut)."},
      {"SPACE COMBAT", "SMOOTH MOTION", [g] { return std::string(g->smooth_frames ? "ON" : "OFF"); },
       [g] { g->smooth_frames = !g->smooth_frames; },
       "Battles drawn at your screen's refresh rate: between the game's 20 steps a second, ships and the camera "
       "glide from one step to the next. The battle itself keeps its original speed. Shows the picture 50 ms late."},
      {"SPACE COMBAT", "NEW STARS", [g] { return std::string(g->new_stars ? "ON" : "OFF"); },
       [g] { g->new_stars = !g->new_stars; },
       "A whole sky made by OpenAFU behind a battle: thousands of stars at fixed places, the galaxy's band and "
       "faint coloured clouds, turning with the view. It also lights the new ship models. Off: the game's own stars."},
      {"SPACE COMBAT", "SHARP STARS", [g] { return std::string(g->sharp_stars ? "ON" : "OFF"); },
       [g] { g->sharp_stars = !g->sharp_stars; },
       "The game's own stars behind a battle are fine round points that glide smoothly as the view turns, "
       "instead of jumping from pixel to pixel.",
       [g] { return !g->new_stars; }},
      {"SPACE COMBAT", "SMOOTH TEXTURES", [g] { return std::string(g->smooth_textures ? "ON" : "OFF"); },
       [g] { g->smooth_textures = !g->smooth_textures; },
       "Hull textures are smoothed between their dots up close and blended down for distant ships, so they "
       "neither look blocky nor sparkle. Off: the crisp dots of the original.",
       [g] { return g->true_colour; }},
      {"SPACE COMBAT", "SLANTED SURFACES", [g] { return std::string(g->anisotropic ? "SHARP" : "SOFT"); },
       [g] { g->anisotropic = !g->anisotropic; },
       "With smooth textures: hull surfaces seen at a flat angle stay sharp instead of blurring "
       "(anisotropic filtering).",
       [g] { return g->true_colour && g->smooth_textures; }},
      {"SPACE COMBAT", "SMOOTH LIGHTING", [g] { return std::string(g->smooth_lighting ? "ON" : "OFF"); },
       [g] { g->smooth_lighting = !g->smooth_lighting; },
       "Light is worked out for every point of a hull from the shape's curves, and it and the distance haze "
       "change gradually instead of in visible bands.",
       [g] { return g->true_colour; }},
      {"SPACE COMBAT", "CLEAN CUT-OUTS", [g] { return std::string(g->clean_cutouts ? "ON" : "OFF"); },
       [g] { g->clean_cutouts = !g->clean_cutouts; },
       "With smooth edges: see-through parts of textures, such as shields, get soft edges and fade properly "
       "with distance instead of breaking up.",
       [g] { return g->true_colour && g->antialiasing > 0; }},
      {"SPACE COMBAT", "GLOW", [g] { return std::string(g->glow ? "ON" : "OFF"); },
       [g] { g->glow = !g->glow; },
       "Phasers, torpedoes, engines and explosions glow softly. Not in the original."},
      {"SPACE COMBAT", "NEW TEXTURES", [g] { return std::string(g->new_textures ? "ON" : "OFF"); },
       [g] { g->new_textures = !g->new_textures; },
       "With full colour: hull pictures from the textures folder beside OpenAFU replace the game's, if "
       "you have any (none come with it). See the README.",
       [g] { return g->true_colour; }},
      {"SPACE COMBAT", "NEW SHIP MODELS", [g] { return std::string(g->ship_models ? "ON" : "OFF"); },
       [g] { g->ship_models = !g->ship_models; },
       "Ships that have a new high-detail model in the Enhancements folder (OpenAFU brings the "
       "Enterprise-D and the Garidian warbird) are drawn with it. Only the picture changes: the battle "
       "plays exactly as the original."},
      {"SPACE COMBAT", "NEW WEAPON EFFECTS", [g] { return std::string(g->weapon_effects ? "ON" : "OFF"); },
       [g] { g->weapon_effects = !g->weapon_effects; },
       "Phasers fire as glowing beams (from the new ship models' phaser arrays), torpedoes glow and leave a "
       "trail, and a hit lights a ripple across a shield bubble around the ship. Only the picture changes: "
       "the battle plays exactly as the original."},
      {"SPACE COMBAT", "MODEL TEXTURES", [g] { return std::string(g->model_textures == 0 ? "FULL" : g->model_textures == 2048 ? "2K" : "1K"); },
       [g] { g->model_textures = g->model_textures == 0 ? 2048 : g->model_textures == 2048 ? 1024 : 0; },
       "The new ship models' texture size. Smaller sizes need less graphics memory and load faster, at "
       "some loss of fine detail up close.",
       [g] { return g->ship_models || g->new_cutscenes; }},
      {"STAR MAPS", "DRAWN BY CARD", [g] { return std::string(g->star_maps ? "ON" : "OFF"); },
       [g] { g->star_maps = !g->star_maps; },
       "Astrogation's galaxy and sector charts are drawn by the graphics card at your screen's full "
       "resolution. Enables the other star map settings."},
      {"STAR MAPS", "SMOOTH LINES", [g] { return std::string(g->smooth_lines ? "ON" : "OFF"); },
       [g] { g->smooth_lines = !g->smooth_lines; },
       "Grid lines, course lines and stars are drawn fine and smooth, exactly where they are, instead of "
       "in whole pixels.",
       [g] { return g->star_maps; }},
      {"STAR MAPS", "SMOOTH PICTURES", [g] { return std::string(g->filtered_pictures ? "ON" : "OFF"); },
       [g] { g->filtered_pictures = !g->filtered_pictures; },
       "The pictures of stars, ships and stations on the charts are smoothed when enlarged or shrunk, and "
       "placed exactly, instead of looking blocky.",
       [g] { return g->star_maps; }},
      {"STAR MAPS", "DEPTH FADE", [g] { return std::string(g->depth_fade ? "ON" : "OFF"); },
       [g] { g->depth_fade = !g->depth_fade; },
       "Far parts of the charts fade towards the background, so near and far are easier to tell apart.",
       [g] { return g->star_maps; }},
      {"STAR MAPS", "WHEEL ZOOM", [g] { return std::string(g->wheel_zoom ? "ON" : "OFF"); },
       [g] { g->wheel_zoom = !g->wheel_zoom; },
       "The mouse wheel brings the galaxy or sector chart nearer or takes it further away. Clicks pick what "
       "you see.",
       [g] { return g->star_maps; }},
      {"STAR MAPS", "SMOOTH TURNING", [g] { return std::string(g->smooth_turning ? "ON" : "OFF"); },
       [g] { g->smooth_turning = !g->smooth_turning; },
       "The charts turn gradually, in parts of a degree, at the original's speed, instead of jumping a "
       "degree at a time.",
       [g] { return g->star_maps; }},
      {"PLANETS", "DRAWN BY CARD", [g] { return std::string(g->planets ? "ON" : "OFF"); },
       [g] { g->planets = !g->planets; },
       "Astrogation's turning planet is drawn by the graphics card as a smooth round sphere of the "
       "original's own surface. Enables the other planet settings."},
      {"PLANETS", "SMOOTH SURFACE", [g] { return std::string(g->smooth_surface ? "ON" : "OFF"); },
       [g] { g->smooth_surface = !g->smooth_surface; },
       "The planet's surface is smoothed between its dots and calm towards the edge instead of blocky and "
       "sparkling.",
       [g] { return g->planets; }},
      {"PLANETS", "SMOOTH SPIN", [g] { return std::string(g->smooth_spin ? "ON" : "OFF"); },
       [g] { g->smooth_spin = !g->smooth_spin; },
       "The planet turns gliding, at the original's speed, instead of in small jumps.",
       [g] { return g->planets; }},
      {"PLANETS", "SUNLIGHT", [g] { return std::string(g->planet_light ? "ON" : "OFF"); },
       [g] { g->planet_light = !g->planet_light; },
       "The planet is lit by its star, with a day side and a night side. Not in the original.",
       [g] { return g->planets; }},
      {"PLANETS", "RELIEF", [g] { return std::string(g->planet_relief ? "ON" : "OFF"); },
       [g] { g->planet_relief = !g->planet_relief; },
       "With sunlight: the surface's light and dark parts stand out as heights that catch the light.",
       [g] { return g->planets && g->planet_light; }},
      {"PLANETS", "ATMOSPHERE", [g] { return std::string(g->planet_air ? "ON" : "OFF"); },
       [g] { g->planet_air = !g->planet_air; },
       "Worlds with air get a thin glowing rim. Not in the original.",
       [g] { return g->planets; }},
      {"SCREEN", "WIDE CANVAS", [g] { return std::string(g->wide_canvas ? "ON" : "OFF"); },
       [g] { g->wide_canvas = !g->wide_canvas; },
       "Use the sides of a wide window for movable dialogue boxes. Room art and films stay centred.",
       [g] { return g->enhanced; }, "GAMEPLAY"},
      {"SCREEN", "SIDE CONTROLS", [g] { return std::string(g->side_controls ? "ON" : "OFF"); },
       [g] { g->side_controls = !g->side_controls; },
       "Use the full height on away missions. Drag items to empty slots and scroll with the wheel.",
       [g] { return g->enhanced && g->wide_canvas; }, "GAMEPLAY"},
      {"SCREEN", "HIDE SIDE PANELS", [g] { return std::string(g->hide_panels ? "ON" : "OFF"); },
       [g] { g->hide_panels = !g->hide_panels; },
       "With side controls: away missions show only the room. Move the pointer to the left edge for the crew "
       "or to the right edge for the items.",
       [g] { return g->enhanced && g->wide_canvas && g->side_controls; }, "GAMEPLAY"},
      {"DIALOGUE", "EXPANDED CHOICES", [g] { return std::string(g->expanded_choices ? "ON" : "OFF"); },
       [g] { g->expanded_choices = !g->expanded_choices; },
       "Fit more replies on screen. Press a number to choose a reply or use the mouse wheel to scroll long lists.",
       [g] { return g->enhanced; }, "GAMEPLAY"},
      {"SAVED GAMES", "EXTRA SLOTS", [g] { return std::string(g->extra_slots ? "ON" : "OFF"); },
       [g] { g->extra_slots = !g->extra_slots; },
       "Scroll past the nine original slots or press End to create another save. Turning this off hides extra slots.",
       [g] { return g->enhanced; }, "GAMEPLAY"},
      {"SAVED GAMES", "CREW MEMBER", [g] { return std::string(g->remember_crew ? "ON" : "OFF"); },
       [g] { g->remember_crew = !g->remember_crew; },
       "Remember which away team member you were controlling when you saved.",
       [g] { return g->enhanced; }, "GAMEPLAY"},
      {"SAVED GAMES", "ITEM ORDER", [g] { return std::string(g->remember_items ? "ON" : "OFF"); },
       [g] { g->remember_items = !g->remember_items; },
       "Keep the order of your carried items when you load a saved game.",
       [g] { return g->enhanced; }, "GAMEPLAY"},
      {"SOUND", "SMOOTH LOOPS", [g] { return std::string(g->smooth_loops ? "ON" : "OFF"); },
       [g] { g->smooth_loops = !g->smooth_loops; },
       "Repeating background sounds, such as the bridge's hum, go round without a click. The original clicks.",
       [g] { return g->enhanced; }, "GAMEPLAY"},
      {"SOUND", "TRANSPORTER SOUNDS", [g] { return std::string(g->transporter_sounds ? "ON" : "OFF"); },
       [g] { g->transporter_sounds = !g->transporter_sounds; },
       "The sounds of beaming out and beaming in, the right way round as in the TV series. Off: the original "
       "game, which has the two swapped.",
       [g] { return g->enhanced; }, "GAMEPLAY"},
  };
}

std::vector<std::string> toggle_sections(const std::vector<Toggle>& toggles) {
  std::vector<std::string> out;
  for (const auto& t : toggles)
    if (std::find(out.begin(), out.end(), t.section) == out.end()) out.push_back(t.section);
  return out;
}

std::string section_heading(const std::string& section) {
  if (section == kGraphics) return "HOW SHOULD OPENAFU DRAW?";
  return section;
}

float lay_out_toggles(const std::vector<Toggle>& toggles, const std::string& section, float x, float y, float w,
                      int columns, float row_h, std::vector<SDL_FRect>& boxes,
                      std::vector<std::pair<std::string, float>>& heads) {
  const float space = 16, gap = 5, col_w = (w - space * float(columns - 1)) / float(columns);
  boxes.assign(toggles.size(), SDL_FRect{});
  heads.clear();
  float ty = y;  // the top of the next row
  int column = 0;
  const char* group = nullptr;
  for (std::size_t k = 0; k < toggles.size(); ++k) {
    if (section != toggles[k].section) continue;
    if (!group || std::strcmp(group, toggles[k].group) != 0) {  // a new group: its name above it
      if (column) {
        ty += row_h + gap;
        column = 0;
      }
      group = toggles[k].group;
      heads.push_back({group, ty + 16});
      ty += 24;
    }
    boxes[k] = {x + float(column) * (col_w + space), ty, col_w, row_h};
    if (++column == columns) {
      column = 0;
      ty += row_h + gap;
    }
  }
  if (column) ty += row_h + gap;
  return ty;
}

}  // namespace afu::platform::lcars
