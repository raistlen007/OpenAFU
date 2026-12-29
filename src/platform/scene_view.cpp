// SPDX-License-Identifier: GPL-3.0-or-later
// The turning and soft stars, the engines' glow and the solid letters are by Scavanger.
#include "scene_view.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>

#include "afu/enhance/image_io.h"
#include "afu/sprite/render.h"

namespace afu::platform {

namespace fs = std::filesystem;
using enhance::Mat4;
using enhance::SceneObject;

namespace {
constexpr float kDeg = 3.14159265358979f / 180.0f;
std::string u8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}
}  // namespace

std::string SceneView::model_file(const SceneObject& o, const enhance::EnhancementLibrary& library) {
  if (o.kind != SceneObject::Kind::Model) return {};
  if (const enhance::ShipConfig* cfg = library.by_name(o.model)) return cfg->variant_path(o.variant);
  std::error_code ec;
  return fs::exists(enhance::utf8_path(o.model), ec) ? o.model : std::string();
}

bool SceneView::load(ModelRenderer& r, const enhance::CinematicScene& scene, const enhance::EnhancementLibrary& library,
                     const std::string& root, const enhance::LoadOptions& options, const Ready& ready, std::vector<std::string>& problems) {
  unload(r);
  scene_ = scene;
  handles_.assign(scene_.objects.size(), -1);
  configs_.assign(scene_.objects.size(), nullptr);
  textures_.assign(scene_.objects.size(), 0);
  surfaces_.assign(scene_.objects.size(), {});
  backdrops_.assign(scene_.objects.size(), -1);
  letters_.assign(scene_.objects.size(), {});
  drawn_.assign(scene_.objects.size(), {});
  bool whole = true;
  for (std::size_t i = 0; i < scene_.objects.size(); ++i) {
    const SceneObject& o = scene_.objects[i];
    if (o.kind == SceneObject::Kind::Model) {
      const std::string glb = model_file(o, library);
      if (glb.empty()) {
        problems.push_back("scene object \"" + o.id + "\": no model \"" + o.model + "\"");
        whole = false;
        continue;
      }
      std::string err;
      if (ready)
        if (auto asset = ready(glb)) handles_[i] = r.upload(std::move(asset), glb + "|" + std::to_string(options.max_texture_size));
      if (handles_[i] < 0) handles_[i] = r.load(glb, options, err);
      if (handles_[i] < 0) {
        problems.push_back(err);
        whole = false;
      }
      configs_[i] = library.by_name(o.model);
    } else if (o.kind == SceneObject::Kind::Backdrop) {
      const std::string file = u8(enhance::utf8_path(root) / "Backdrops" / enhance::utf8_path(o.backdrop.shader));
      std::vector<std::uint8_t> source;
      std::string err;
      if (!enhance::read_binary_file(file, source)) err = "cannot be read";
      else backdrops_[i] = r.load_backdrop(std::string(source.begin(), source.end()), err);
      if (backdrops_[i] < 0) {
        problems.push_back(file + ": " + err);
        whole = false;
      }
    } else if (o.kind == SceneObject::Kind::Text) {
      std::string err;
      const std::string file = u8(enhance::utf8_path(root) / "Fonts" / enhance::utf8_path(o.text.font));
      if (enhance::read_lettering(file, letters_[i], err)) {
        const std::string c = enhance::missing_glyph(letters_[i], o.text.lines);
        if (!c.empty()) err = file + " has no \"" + c + "\"";
      }
      if (!err.empty()) {
        problems.push_back(err);
        whole = false;
      }
    } else if (o.kind == SceneObject::Kind::Planet && !o.planet.surface.empty()) {
      const std::string file = u8(enhance::utf8_path(root) / "Planets" / enhance::utf8_path(o.planet.surface));
      std::vector<std::uint8_t> source;
      std::string err;
      std::vector<enhance::ScenePlanet::Close> close = o.planet.close;
      if (options.max_texture_size > 0)
        for (enhance::ScenePlanet::Close& c : close) c.size = std::min(c.size, std::max(512, options.max_texture_size));
      const int cap = options.max_texture_size > 0 ? std::max(256, options.max_texture_size / 2) : o.planet.size;  // (a quarter turn, not a whole picture)
      if (!enhance::read_binary_file(file, source)) err = "cannot be read";
      else surfaces_[i] = r.paint_planet(std::string(source.begin(), source.end()), std::min(o.planet.size, cap), o.planet.seed, o.planet.features, close, o.planet.light_range, err);
      if (!surfaces_[i].paint) {
        problems.push_back(file + ": " + err);
        whole = false;
      }
    } else if (o.kind == SceneObject::Kind::Planet && !o.planet.texture.empty()) {
      std::vector<std::uint8_t> bytes, rgba;
      int w = 0, h = 0;
      const fs::path file = enhance::utf8_path(root) / "Environments" / enhance::utf8_path(o.planet.texture);
      if (enhance::read_binary_file(u8(file), bytes) && enhance::decode_image(bytes, w, h, rgba))
        textures_[i] = r.texture_rgba(rgba.data(), w, h, true, true, true);
      else problems.push_back("planet \"" + o.id + "\": cannot read Environments/" + o.planet.texture + "; plain colour shown");
    }
  }
  return whole;
}

void SceneView::unload(ModelRenderer& r) {
  for (unsigned t : textures_)
    if (t) r.delete_texture(t);
  textures_.clear();
  for (PlanetSurface& s : surfaces_) r.delete_surface(s);
  surfaces_.clear();
  for (int b : backdrops_) r.delete_backdrop(b);
  backdrops_.clear();
  for (const DrawnText& d : drawn_)
    if (d.texture) r.delete_texture(d.texture);
  drawn_.clear();
  letters_.clear();
  if (held_) r.delete_texture(held_);
  held_ = 0;
  held_event_ = -1;
  handles_.clear();
  configs_.clear();
}

void SceneView::picture_rect(const std::string& aspect, int ww, int wh, int& x, int& y, int& w, int& h) {
  x = 0, y = 0, w = ww, h = wh;
  float a = 0;
  if (aspect == "4:3") a = 4.0f / 3.0f;
  else if (aspect == "8:5") a = 1.6f;
  else if (aspect == "16:9") a = 16.0f / 9.0f;
  else if (aspect == "1.85:1") a = 1.85f;
  else if (aspect == "2.39:1") a = 2.39f;
  if (a <= 0 || wh < 1) return;
  if (float(ww) / float(wh) > a) { w = int(float(wh) * a); x = (ww - w) / 2; }
  else { h = int(float(ww) / a); y = (wh - h) / 2; }
}

void SceneView::draw(ModelRenderer& r, double t, unsigned target_fbo, int x, int y, int w, int h, const RenderQuality& quality, bool shadows,
                     int lod, const enhance::StarTravel* travel) const {
  if (w < 1 || h < 1) return;
  // a dissolve: the shot before stands still, as it was at its end, and fades over the new one
  for (std::size_t k = 0; k < scene_.events.size(); ++k) {
    const enhance::SceneEvent& e = scene_.events[k];
    if (e.type != "dissolve" || t < e.t || t >= e.t + e.params.num("duration", 1)) continue;
    const double before = e.params.num("before", -1);  // where the shot before goes on in the scene's time: then it keeps moving
    if (before >= 0) {
      draw_shot(r, before + (t - e.t), scene_.shot_at(before + (t - e.t)), 1, target_fbo, x, y, w, h, quality, shadows, lod, travel);
      held_ = r.hold_picture(target_fbo, x, y, w, h, held_);
      held_event_ = -1;
    } else if (held_event_ != int(k) || held_w_ != w || held_h_ != h) {
      draw(r, e.t - 1e-3, target_fbo, x, y, w, h, quality, shadows, lod, travel);
      held_ = r.hold_picture(target_fbo, x, y, w, h, held_);
      held_event_ = int(k), held_w_ = w, held_h_ = h;
    }
    draw_shot(r, t, scene_.shot_at(t), 1, target_fbo, x, y, w, h, quality, shadows, lod, travel);
    const float u = float((t - e.t) / e.params.num("duration", 1)), a = 1 - u * u * (3 - 2 * u);
    auto v = [&](float px, float py) { return ModelRenderer::Vertex2D{px * float(w), py * float(h), px, 1 - py, 1, 1, 1, a}; };
    r.draw_2d_at(target_fbo, x, y, w, h, {v(0, 0), v(1, 0), v(0, 1), v(1, 0), v(1, 1), v(0, 1)}, held_, true);
    return;
  }
  held_event_ = -1;
  const int shot = scene_.shot_at(t);
  const float share = scene_.shot_share(shot, t);
  const auto film = [&](int k) { return k >= 0 && scene_.shots[std::size_t(k)].film; };
  if (film_ && scene_.shows_film())  // wound on under the other shots too: catching up at the cut would take too long
    film_->wind_to(scene_.film_picture(t, share < 1 && film(shot - 1) ? shot - 1 : shot, film_->us_per_frame() / 1e6));
  if (share < 1) draw_shot(r, t, shot - 1, 1, target_fbo, x, y, w, h, quality, shadows, lod, travel);
  draw_shot(r, t, shot, share, target_fbo, x, y, w, h, quality, shadows, lod, travel);
}

void SceneView::draw_shot(ModelRenderer& r, double t, int shot, float share, unsigned target_fbo, int x, int y, int w, int h, const RenderQuality& quality, bool shadows,
                          int lod, const enhance::StarTravel* travel) const {
  if (shot >= 0 && scene_.shots[std::size_t(shot)].film) {
    draw_film(r, t, shot, share, target_fbo, x, y, w, h);
    return;
  }
  RenderQuality q = quality;
  q.shadow_size = std::max(q.shadow_size, 4096);  // scenes show ships close up
  q.shadow_softness = std::max(q.shadow_softness, 1.5f);
  enhance::SceneState st;
  enhance::evaluate(scene_, t, st, shot);
  RenderCamera cam;
  cam.width = w;
  cam.height = h;
  cam.fov_y = enhance::framed_fov(st, float(w) / float(h)) * kDeg;
  cam.eye = st.eye;
  cam.view = Mat4::look_at(st.eye, st.look, st.up);
  cam.projection = Mat4::perspective(cam.fov_y, float(w) / float(h), st.camera.near_m, st.camera.far_m);
  const enhance::SceneEnvironment& e = st.environment;
  RenderEnvironment env;
  std::copy(e.background, e.background + 3, env.background);
  std::copy(e.ambient, e.ambient + 3, env.sky);
  for (int k = 0; k < 3; ++k) env.ground[k] = e.ambient[k] * 0.35f;
  env.star_count = e.star_count;
  env.star_seed = e.star_seed;
  env.star_brightness = e.star_brightness;
  env.star_size = e.star_size;
  env.star_soft = e.star_soft;
  env.warp = e.warp;
  env.exposure = e.exposure;
  env.bloom = e.bloom;
  env.fade = scene_.shows_film(t) ? 1 : e.fade;  // (the original's picture belongs here: the game shows it)
  env.flash = e.flash;
  env.drift_count = e.drift_count;
  if (e.drift_count > 0) {
    enhance::SceneState open;
    enhance::evaluate(scene_, enhance::shutter_open(scene_, t, e.shutter, shot), open, shot);
    env.drift_depth = e.drift_depth;
    env.drift_distant = e.drift_distant;
    env.distant_speed = e.distant_speed;
    env.star_travel = e.star_travel;
    env.star_turn = e.star_turn;
    env.open_turn = open.environment.star_turn;
    env.open_travel = open.environment.star_travel;
    env.open_eye = open.eye;
    env.open_view = Mat4::look_at(open.eye, open.look, open.up);
    if (travel && e.drift_per_warp > 0) {
      const double boxes = travel->distance * double(e.drift_per_warp) / double(e.drift_depth), whole = std::floor(boxes);
      env.star_turns = int(std::fmod(whole, 1024.0));
      env.star_travel = {0, 0, float((boxes - whole) * double(e.drift_depth))};
      env.open_travel = {0, 0, env.star_travel.z - travel->speed * e.drift_per_warp * e.shutter};
    }
  }
  std::vector<RenderLight> lights;
  for (const enhance::SceneLight& l : st.lights) {
    RenderLight rl;
    rl.type = l.type == enhance::SceneLight::Type::Point ? RenderLight::Type::Point
            : l.type == enhance::SceneLight::Type::Ambient ? RenderLight::Type::Ambient : RenderLight::Type::Directional;
    rl.direction = l.direction;
    rl.position = l.on.empty() ? l.position : st.place(l.on, l.position);
    for (int k = 0; k < 3; ++k) rl.colour[k] = l.colour[k] * l.intensity;
    rl.range = l.range;
    rl.shadows = l.shadows && shadows;
    lights.push_back(rl);
  }
  // Models that are only partly there (a ship that cloaks) are laid over the picture without them, one after the other:
  // a ship is then as see-through as the scene says, whatever parts of it lie behind each other.
  // (One with a ripple or a transport is drawn by itself anyway and laid into the same picture, behind what stands before it.)
  const auto alone = [](const SceneObject& o) { return o.ripple.size > 0 || o.transport.start >= 0; };
  std::vector<std::size_t> faint;
  for (std::size_t i = 0; i < st.objects.size(); ++i)
    if (const SceneObject& o = st.objects[i]; o.kind == SceneObject::Kind::Model && o.visible && o.opacity > 0 && o.opacity < 1 && !alone(o)) faint.push_back(i);
  for (std::size_t pass = 0; pass <= faint.size(); ++pass) {
  r.begin(cam, env, lights);
  for (std::size_t i = 0; i < st.objects.size(); ++i) {
    const SceneObject& o = st.objects[i];
    if (!o.visible) continue;
    if (o.kind == SceneObject::Kind::Planet) {
      RenderPlanet p;
      p.position = o.position;
      p.radius = o.planet.radius * o.scale.x;
      std::copy(o.planet.colour, o.planet.colour + 3, p.colour);
      std::copy(o.planet.atmosphere, o.planet.atmosphere + 3, p.atmosphere);
      p.atmosphere_thickness = o.planet.atmosphere_thickness;
      p.atmosphere_density = o.planet.atmosphere_density;
      p.haze = o.planet.haze;
      std::copy(o.planet.cloud, o.planet.cloud + 3, p.cloud);
      p.relief = o.planet.relief;
      p.detail = o.planet.detail;
      p.sun = o.planet.sun;
      p.rotation = o.rotation;
      p.night = o.planet.light_wrap;
      p.spin = o.planet.spin_period > 0 ? float(t / o.planet.spin_period * 6.283185307) : 0;
      p.texture = i < textures_.size() ? textures_[i] : 0;
      if (i < surfaces_.size()) p.surface = surfaces_[i];
      if (o.planet.lights > 0 || !o.planet.ring.empty()) p.more = &o.planet;
      p.opacity = std::clamp(o.opacity, 0.0f, 1.0f);
      r.add(p);
      continue;
    }
    if (o.kind == SceneObject::Kind::Backdrop) {
      RenderBackdrop b;
      b.shader = i < backdrops_.size() ? backdrops_[i] : -1;
      b.progress = o.backdrop.progress;
      b.opacity = o.opacity;
      b.sun = o.backdrop.sun;
      r.add(b);
      continue;
    }
    if (o.kind == SceneObject::Kind::Ray) {
      auto placed = [&](const enhance::Vec3& v, const std::string& on) {
        const int k = scene_.find_object(on);
        if (k < 0) return v;
        const SceneObject& b = st.objects[std::size_t(k)];
        return b.position + b.rotation.rotate({v.x * b.scale.x, v.y * b.scale.y, v.z * b.scale.z});
      };
      std::vector<enhance::Vec3> way{placed(o.position, o.ray.on)};
      for (const enhance::Vec3& p : o.ray.path) way.push_back(placed(p, o.ray.on));
      way.push_back(placed(o.ray.to, o.ray.to_on));
      float all = 0;
      for (std::size_t k = 1; k < way.size(); ++k) all += enhance::length(way[k] - way[k - 1]);
      const float start = std::clamp(o.ray.start, 0.0f, 1.0f) * all, end = std::clamp(o.ray.end, 0.0f, 1.0f) * all;
      if (end <= start) continue;
      RenderRay ray;  // the part of the way from start to end
      float gone = 0;
      for (std::size_t k = 1; k < way.size(); ++k) {
        const enhance::Vec3 step = way[k] - way[k - 1];
        const float len = enhance::length(step);
        if (len > 0 && gone + len > start && gone < end) {
          if (ray.points.empty()) ray.points.push_back(way[k - 1] + step * (std::max(start - gone, 0.0f) / len));
          ray.points.push_back(way[k - 1] + step * (std::min(end - gone, len) / len));
        }
        gone += len;
      }
      ray.soft_start = o.ray.soft_start;
      ray.soft_end = o.ray.soft_end;
      ray.width = o.ray.width;
      for (int k = 0; k < 3; ++k) ray.colour[k] = o.ray.colour[k] * o.ray.brightness;
      r.add(ray);
      continue;
    }
    if (o.kind == SceneObject::Kind::Fireball) {
      RenderFireball f;
      f.position = o.position;
      if (const int on = scene_.find_object(o.fireball.on); on >= 0) {
        const SceneObject& b = st.objects[std::size_t(on)];
        f.position = b.position + b.rotation.rotate({o.position.x * b.scale.x, o.position.y * b.scale.y, o.position.z * b.scale.z});
      }
      for (int k = 0; k < 3; ++k) f.colour[k] = o.fireball.colour[k] * o.fireball.brightness;
      f.core = o.fireball.core * o.scale.x;
      f.size = o.fireball.size * o.scale.x;
      f.rough = o.fireball.rough;
      f.time = float(t);
      f.seed = float(i) * 7.3f;
      r.add(f);
      continue;
    }
    if (o.kind == SceneObject::Kind::Flare) {
      RenderFlare f;
      f.position = o.position;
      for (int k = 0; k < 3; ++k) f.colour[k] = o.flare.colour[k] * o.flare.brightness;
      f.size = o.flare.size * o.scale.x;
      f.vertical = o.flare.vertical * o.scale.y;
      f.horizontal = o.flare.horizontal * o.scale.x;
      f.beam = o.flare.beam;
      f.points = int(o.flare.line.size());
      f.width = o.flare.width * o.scale.x;
      for (int k = 0; k < f.points; ++k) {
        f.line[k] = st.place(o.flare.on, o.flare.line[k]);
        const enhance::Vec3 way = st.place(o.flare.on, o.flare.line[k] + o.flare.out[k]) - f.line[k], to = cam.eye - f.line[k];
        const float u = enhance::length(way) * enhance::length(to);
        const float facing = u > 0 ? (way.x * to.x + way.y * to.y + way.z * to.z) / u : 1.0f;
        f.seen[k] = std::clamp((facing + 0.25f) / 0.35f, 0.0f, 1.0f);  // (its glow still shows a little past the edge)
      }
      if (f.points > 1) f.position = f.line[f.points / 2];
      if (o.flare.disc) {  // the disc shines as soon as it is there; the brightness is its glare's
        f.disc = o.flare.brightness > 0;
        f.behind = o.flare.behind;
        f.glare = o.flare.brightness;
        for (int k = 0; k < 3; ++k) f.colour[k] = f.disc ? o.flare.colour[k] : 0;
      }
      f.glow = o.flare.glow;
      f.end = o.position + o.flare.to;
      if (const int on = f.points > 1 ? -1 : scene_.find_object(o.flare.on); on >= 0) {
        const SceneObject& b = st.objects[std::size_t(on)];
        auto placed = [&](const enhance::Vec3& v) { return b.position + b.rotation.rotate({v.x * b.scale.x, v.y * b.scale.y, v.z * b.scale.z}); };
        f.position = placed(f.position);
        f.end = placed(f.end);
      }
      r.add(f);
      continue;
    }
    if (o.kind == SceneObject::Kind::Beam) {
      const enhance::SceneBeam& s = o.beam;
      const enhance::Vec3 a = st.place(s.from, s.from_offset), b = st.place(s.to, s.to_offset);
      const float u0 = std::clamp(s.start, 0.0f, 1.0f), u1 = std::clamp(s.reach, 0.0f, 1.0f);
      if (u1 <= u0 || s.brightness <= 0) continue;
      RenderBeam rb;
      rb.a = a + (b - a) * u0;
      rb.b = a + (b - a) * u1;
      rb.along = enhance::length(b - a) * u0;
      for (int k = 0; k < 3; ++k) rb.colour[k] = s.colour[k] * s.brightness;
      rb.width_a = s.width * (1 + (s.spread - 1) * u0);
      rb.width_b = s.width * (1 + (s.spread - 1) * u1);
      rb.tractor = s.tractor;
      rb.time = float(t);
      r.add(rb);
      continue;
    }
    if (o.kind == SceneObject::Kind::Fire) {
      const enhance::SceneFire& s = o.fire;
      RenderFire rf;
      rf.position = st.place(s.on, o.position);
      rf.direction = enhance::normalized(st.place(s.on, o.position + s.direction) - rf.position);
      rf.length = s.length * o.scale.y;
      rf.width = s.width * o.scale.x;
      rf.ball = s.ball;
      rf.seed = s.seed;
      rf.time = float(t * s.speed);
      rf.brightness = s.brightness;
      std::copy(s.colour, s.colour + 3, rf.colour);
      r.add(rf);
      continue;
    }
    if (o.kind == SceneObject::Kind::Sparks) {
      const enhance::SceneSparks& s = o.sparks;
      const auto rnd = [&s](std::size_t source, int turn, int what) {  // 0 to 1, always the same for one burst
        std::uint32_t h = s.seed * 2654435761u ^ std::uint32_t(source + 1) * 40503u ^ std::uint32_t(turn + 7) * 2246822519u ^ std::uint32_t(what + 1) * 3266489917u;
        h = (h ^ (h >> 15)) * 2246822519u;
        h = (h ^ (h >> 13)) * 3266489917u;
        return float((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f;
      };
      for (std::size_t k = 0; k < s.sources.size(); ++k) {
        const enhance::SceneSparks::Source& from = s.sources[k];
        const float every = s.every * (0.7f + 0.6f * rnd(k, 0, 0)), clock = float(t) / every + rnd(k, 0, 1);
        for (int turn = int(std::floor(clock)) - 1; turn <= int(std::floor(clock)); ++turn) {
          if (rnd(k, turn, 2) < 0.2f) continue;  // now and then a source stays dark
          RenderSparks rs;
          rs.age = (clock - float(turn) - 0.8f * rnd(k, turn, 3)) * every;
          if (rs.age <= 0 || rs.age >= RenderSparks::kLongest) continue;
          const float strength = 0.35f + 0.65f * rnd(k, turn, 4);
          rs.position = st.place(s.on, from.position);
          const enhance::Vec3 way = st.place(s.on, from.position + from.direction) - rs.position;
          const float scale = enhance::length(way);
          if (scale <= 0) continue;
          rs.direction = way * (1 / scale);
          rs.reach = from.reach * scale * (0.6f + 0.4f * strength);
          rs.spread = s.spread * kDeg;
          rs.count = int(float(s.count) * strength);
          rs.seed = unsigned(rnd(k, turn, 5) * 997);
          rs.brightness = s.brightness;
          r.add(rs);
        }
      }
      continue;
    }
    if (o.kind == SceneObject::Kind::Burst) {
      const enhance::SceneBurst& s = o.burst;
      RenderBurst rb;
      rb.position = o.position;
      rb.drift = s.drift;
      rb.age = float(t) - s.start;
      rb.life = s.life;
      rb.radius = s.radius;
      rb.brightness = s.brightness;
      rb.puffs = s.puffs;
      rb.sparks = s.sparks;
      rb.seed = s.seed;
      std::copy(s.colour, s.colour + 3, rb.colour);
      r.add(rb);
      continue;
    }
      if (i >= handles_.size() || handles_[i] < 0 || o.opacity <= 0) continue;
      if (std::find(faint.begin() + std::ptrdiff_t(pass), faint.end(), i) != faint.end()) continue;
    ModelRenderer::Instance in;
    in.model = handles_[i];
    in.world = Mat4::trs(o.position, o.rotation, o.scale);
    in.config = configs_[i];
    in.time = t;
    in.emission = o.emission;
    in.lod = lod;
    const auto layer = std::find(faint.begin(), faint.end(), i);  // (the layer of this pass is whole here: `cover` thins it; those below it keep their own)
    in.opacity = alone(o) || (pass > 0 && layer < faint.begin() + std::ptrdiff_t(pass - 1)) ? o.opacity : 1;
    in.shadows = o.shadows;
    in.ripple = o.ripple.size;
    in.ripple_length = o.ripple.length;
    in.ripple_period = o.ripple.period;
    if (o.transport.start >= 0 && t >= o.transport.start) {
      const auto b = sprite::ScaledPicture::Beam::at(float(t - o.transport.start), true, o.transport.duration, o.transport.linger);
      if (b.tail >= 1) continue;
      in.transport = {b.seconds, b.opacity, b.progress, b.tail, o.transport.seed, o.transport.height, o.transport.heart};
    }
    const enhance::ModelAsset* a = r.asset(in.model);
    if (a && !o.animation.empty())
      for (std::size_t k = 0; k < a->animations.size(); ++k)
        if (a->animations[k].name == o.animation) {
          in.animation = int(k);
          const float d = std::max(1e-3f, a->animations[k].duration);
          in.animation_time = o.animation_loop ? std::fmod(st.animation_time[i], d) : std::min(st.animation_time[i], d);
        }
    if (in.config) {
      const auto it = in.config->variants.find(o.variant);
      if (it != in.config->variants.end()) in.lod_rules = &it->second.lods;
    }
    r.add(in);
  }
    r.render_hdr(target_fbo, x, y, w, h, q, (pass == 0 ? 1.0f : st.objects[faint[pass - 1]].opacity) * share);
  }
  draw_texts(r, st, target_fbo, x, y, w, h);
}

// The original film's picture that draw() has wound to: 320 x 200 square points, as the new cameras take them, in the middle.
void SceneView::draw_film(ModelRenderer& r, double t, int shot, float share, unsigned target_fbo, int x, int y, int w, int h) const {
  enhance::SceneState st;
  enhance::evaluate(scene_, t, st, shot);
  const float light = 1 - std::clamp(st.environment.fade, 0.0f, 1.0f);
  auto fill = [&](float x0, float y0, float x1, float y1, float c, unsigned texture) {
    auto v = [&](float px, float py, float u, float s) { return ModelRenderer::Vertex2D{px, py, u, s, c, c, c, share}; };
    r.draw_2d_at(target_fbo, x, y, w, h,
                 {v(x0, y0, 0, 0), v(x1, y0, 1, 0), v(x0, y1, 0, 1), v(x1, y0, 1, 0), v(x1, y1, 1, 1), v(x0, y1, 0, 1)}, texture, true);
  };
  const float W = float(w), H = float(h), pw = std::min(W, H * 1.6f), ph = pw / 1.6f;
  const unsigned picture = film_ ? film_->texture(r) : 0;
  if (!picture || pw < W - 1 || ph < H - 1) fill(0, 0, W, H, 0, 0);
  if (!picture) return;
  // (a picture made for 8:5 is a point off at most, by rounding: filled)
  if (pw >= W - 1 && ph >= H - 1) fill(0, 0, W, H, light, picture);
  else fill((W - pw) / 2, (H - ph) / 2, (W + pw) / 2, (H + ph) / 2, light, picture);
}

void SceneView::draw_texts(ModelRenderer& r, const enhance::SceneState& st, unsigned target_fbo, int x, int y, int w, int h) const {
  bool ahead = false;
  for (std::size_t i = 0; i < st.objects.size() && i < drawn_.size(); ++i) {
    const SceneObject& o = st.objects[i];
    if (o.kind != SceneObject::Kind::Text) continue;
    DrawnText& d = drawn_[i];
    const bool shown = o.visible && o.opacity > 0 && o.scale.x > 0;
    // one text a picture is drawn ahead of its time: a large one takes longer than a picture may
    if (!shown && (ahead || d.height == h)) continue;
    if (d.height != h) {
      ahead = true;
      if (d.texture) r.delete_texture(d.texture);
      d = DrawnText{};
      d.height = h;
      d.detail = std::clamp(scene_.largest_scale(scene_.objects[i]), 1.0f, 3.0f);
      const enhance::TextPicture pic = enhance::draw_text(letters_[i], o.text.lines, float(h) * d.detail);
      if (pic.w < 1) continue;
      d.texture = r.texture_r8(pic.coverage.data(), pic.w, pic.h, true);
      d.left = float(pic.left) / d.detail;
      d.top = float(pic.top) / d.detail;
      d.w = float(pic.w) / d.detail;
      d.h = float(pic.h) / d.detail;
    }
    if (!d.texture || !shown) continue;
    // whole pixels from the middle, so a still text is as sharp as it was drawn
    const float cx = float(w / 2) + o.position.x * float(h), cy = float(h) / 2 - o.position.y * float(h);
    const bool solid = scene_.objects[i].text.depth > 0;
    const float vx = float(w / 2) + o.text.vanish[0] * float(h), vy = o.text.vanish[1] * float(h);
    float x0 = cx + d.left * o.scale.x, y0 = cy + d.top * o.scale.y;
    if (solid) {  // it moves away along the lines its sides run along
      x0 = vx + (cx + d.left - vx) * o.scale.x;
      y0 = vy + (cy + d.top - vy) * o.scale.y;
    }
    const float x1 = x0 + d.w * o.scale.x, y1 = y0 + d.h * o.scale.y;
    float c[4] = {0, 0, 0, std::min(1.0f, o.opacity)};
    for (int k = 0; k < 3; ++k) {
      const float dark = o.text.colour[k] * (1 - std::clamp(st.environment.fade, 0.0f, 1.0f));
      c[k] = dark + (1 - dark) * std::clamp(st.environment.flash, 0.0f, 1.0f);
    }
    if (solid) {
      const float rect[4] = {x0, y0, x1, y1}, dark = 1 - std::clamp(st.environment.fade, 0.0f, 1.0f);
      const float side[4] = {o.text.side[0] * dark, o.text.side[1] * dark, o.text.side[2] * dark, c[3]};
      r.draw_sides_at(target_fbo, x, y, w, h, d.texture, rect, vx, vy, o.text.depth * o.scale.x, side);
    }
    auto v = [&](float px, float py, float u, float t) { return ModelRenderer::Vertex2D{px, py, u, t, c[0], c[1], c[2], c[3]}; };
    r.draw_2d_at(target_fbo, x, y, w, h,
                 {v(x0, y0, 0, 0), v(x1, y0, 1, 0), v(x0, y1, 0, 1), v(x1, y0, 1, 0), v(x1, y1, 1, 1), v(x0, y1, 0, 1)}, d.texture, false);
  }
}

}  // namespace afu::platform
