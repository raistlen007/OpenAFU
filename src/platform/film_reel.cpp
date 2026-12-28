// SPDX-License-Identifier: GPL-3.0-or-later
#include "film_reel.h"

#include <utility>

#include "model_renderer.h"

namespace afu::platform {

bool FilmReel::open(std::vector<std::uint8_t> bytes) {
  bytes_ = std::move(bytes);
  film_ = std::make_unique<FvfDecoder>();
  on_card_ = 0;
  ended_ = false;
  if (film_->open(bytes_) && film_->next()) return true;
  film_.reset();
  return false;
}

void FilmReel::wind_to(int picture) {
  if (!film_) return;
  const int want = picture < 0 ? 1 : picture + 1;  // (the decoder counts those it has read)
  if (want < film_->frame()) {
    auto again = std::make_unique<FvfDecoder>();
    if (!again->open(bytes_)) return;
    film_ = std::move(again);
    ended_ = false;
  }
  while (!ended_ && film_->frame() < want) ended_ = !film_->next();
}

unsigned FilmReel::texture(ModelRenderer& r) {
  if (!film_ || (texture_ && film_->frame() == on_card_)) return texture_;
  std::vector<std::uint8_t> px(320 * 200 * 4);
  for (std::size_t k = 0; k < 320 * 200; ++k) {
    const std::uint32_t c = film_->rgb()[k];
    px[k * 4] = std::uint8_t(c >> 16), px[k * 4 + 1] = std::uint8_t(c >> 8), px[k * 4 + 2] = std::uint8_t(c), px[k * 4 + 3] = 255;
  }
  if (texture_) r.delete_texture(texture_);
  texture_ = r.texture_rgba(px.data(), 320, 200, false, false, false);
  on_card_ = film_->frame();
  return texture_;
}

void FilmReel::close(ModelRenderer& r) {
  if (texture_) r.delete_texture(texture_);
  texture_ = 0;
  on_card_ = 0;
  film_.reset();
  bytes_.clear();
}

}  // namespace afu::platform
