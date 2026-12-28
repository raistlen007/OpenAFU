// SPDX-License-Identifier: GPL-3.0-or-later
// An original film's pictures by number, as a texture: for the scenes that show the film in some of their shots
// (SceneView::set_film) and for the cutscene player's comparison. The one place to give them better pictures.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "afu/fvf.h"

namespace afu::platform {

class ModelRenderer;

class FilmReel {
 public:
  // False if this is not a film that can be read.
  bool open(std::vector<std::uint8_t> bytes);
  bool is_open() const { return film_ != nullptr; }
  int us_per_frame() const { return film_ ? film_->us_per_frame() : 66666; }
  // Winds to this picture (counted from 0). Each picture builds on the one before it, so going back reads the film
  // from its start. Past the end, or where the film is broken, the last good picture stays.
  void wind_to(int picture);
  // The picture there as a texture (0: none). It belongs to the reel.
  unsigned texture(ModelRenderer& r);
  void close(ModelRenderer& r);

 private:
  std::vector<std::uint8_t> bytes_;
  std::unique_ptr<FvfDecoder> film_;
  bool ended_ = false;
  unsigned texture_ = 0;
  int on_card_ = 0;  // FvfDecoder::frame() of the texture's picture
};

}  // namespace afu::platform
