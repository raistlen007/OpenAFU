// SPDX-License-Identifier: GPL-3.0-or-later
// A real-time cinematic scene (afu::enhance::CinematicScene) on the graphics card: its models and planet
// textures loaded, and its picture at any time drawn with a ModelRenderer. Used by the game
// (cinematic_player.*) and by the model viewer, so both show the same picture.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "afu/enhance/cinematic.h"
#include "afu/enhance/lettering.h"
#include "afu/enhance/ship_config.h"
#include "film_reel.h"
#include "model_renderer.h"

namespace afu::platform {

class SceneView {
 public:
  // A model already read by someone else (a loading thread); null: read it now.
  using Ready = std::function<std::unique_ptr<enhance::ModelAsset>(const std::string& glb)>;

  // Loads what the scene shows. False if a model is missing or broken (problems says why; the rest is still
  // shown). `library` must outlive this object; `root` is the Enhancements folder.
  bool load(ModelRenderer& r, const enhance::CinematicScene& scene, const enhance::EnhancementLibrary& library, const std::string& root,
            const enhance::LoadOptions& options, const Ready& ready, std::vector<std::string>& problems);
  // Lets go of the planet textures, backdrops and letters (the models stay with the renderer).
  void unload(ModelRenderer& r);

  // The original film, for the shots that show it (null: they stay black). It must outlive this object or be taken away.
  void set_film(FilmReel* film) { film_ = film; }

  // `travel`: the game's own ship under way, for stars with "per_warp" (the camera looks along +Z there).
  // The picture at time t into target_fbo's rectangle (x, y from the bottom left).
  void draw(ModelRenderer& r, double t, unsigned target_fbo, int x, int y, int w, int h, const RenderQuality& q, bool shadows = true,
            int lod = -1, const enhance::StarTravel* travel = nullptr) const;

  const enhance::CinematicScene& scene() const { return scene_; }
  int first_model() const { return handles_.empty() ? -1 : handles_[0]; }

  // The file of a scene object's model ("" if there is none).
  static std::string model_file(const enhance::SceneObject& o, const enhance::EnhancementLibrary& library);
  // The picture's rectangle in a window (from the top left): "fill", or bars around a fixed shape.
  static void picture_rect(const std::string& aspect, int ww, int wh, int& x, int& y, int& w, int& h);

 private:
  enhance::CinematicScene scene_;
  FilmReel* film_ = nullptr;
  std::vector<int> handles_;  // per object (-1: not a model, or missing)
  std::vector<const enhance::ShipConfig*> configs_;
  std::vector<unsigned> textures_;  // per object (planets)
  std::vector<PlanetSurface> surfaces_;  // per object (planets painted by a shader)
  std::vector<int> backdrops_;      // per object: the renderer's handles (-1: none)
  std::vector<enhance::Lettering> letters_;  // per object (texts)
  // the texts' pictures, drawn for one window size at a time
  struct DrawnText {
    unsigned texture = 0;
    int height = 0;       // of the picture it was drawn for
    float detail = 1;     // drawn this many times larger (for a text that grows)
    float left = 0, top = 0, w = 0, h = 0;  // from the picture's middle, in its pixels
  };
  mutable std::vector<DrawnText> drawn_;
  // the last picture of the shot before a dissolve
  mutable unsigned held_ = 0;
  mutable int held_event_ = -1, held_w_ = 0, held_h_ = 0;
  // One shot (as in enhance::evaluate), covering what is there by share.
  void draw_shot(ModelRenderer& r, double t, int shot, float share, unsigned target_fbo, int x, int y, int w, int h, const RenderQuality& q,
                 bool shadows, int lod, const enhance::StarTravel* travel) const;
  void draw_film(ModelRenderer& r, double t, int shot, float share, unsigned target_fbo, int x, int y, int w, int h) const;
  void draw_texts(ModelRenderer& r, const enhance::SceneState& st, unsigned target_fbo, int x, int y, int w, int h) const;
};

}  // namespace afu::platform
