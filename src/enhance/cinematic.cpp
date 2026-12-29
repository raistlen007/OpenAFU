// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/enhance/cinematic.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "afu/enhance/ship_config.h"

namespace afu::enhance {

namespace fs = std::filesystem;

namespace {

constexpr float kDeg = 3.14159265358979f / 180.0f;

Ease ease_of(const std::string& s, bool& ok) {
  ok = true;
  if (s.empty() || s == "linear") return Ease::Linear;
  if (s == "step") return Ease::Step;
  if (s == "smooth") return Ease::Smooth;
  if (s == "in" || s == "ease-in" || s == "ease_in") return Ease::In;
  if (s == "out" || s == "ease-out" || s == "ease_out") return Ease::Out;
  if (s == "in_out" || s == "in-out" || s == "ease-in-out" || s == "ease_in_out") return Ease::InOut;
  if (s == "spline") return Ease::Spline;
  ok = false;
  return Ease::Linear;
}

bool read_vec3(const Json& j, Vec3& v) {
  if (!j.is_array() || j.size() != 3) return false;
  v = {float(j[0].as_number()), float(j[1].as_number()), float(j[2].as_number())};
  return true;
}

Quat rotation_of(const Json& obj, bool& found) {
  found = true;
  float v[4];
  if (obj.vec("orientation", v, 4)) return normalized(Quat{v[0], v[1], v[2], v[3]});
  if (obj.vec("rotation", v, 3)) return from_euler_deg(v[0], v[1], v[2]);
  found = false;
  return {};
}

// Numbers per key for a property (0: a text property; -1: unknown).
int width_of(const std::string& object_kind, const std::string& prop, bool& rotation) {
  rotation = false;
  if (prop == "position" || prop == "target" || prop == "direction" || prop == "colour" || prop == "color" ||
      prop == "background" || prop == "ambient" || prop == "scale" || prop == "sun" || prop == "star_travel" || prop == "to")
    return 3;
  if (prop == "rotation") { rotation = true; return 3; }
  if (prop == "orientation" || prop == "star_turn") { rotation = true; return 4; }
  if (prop == "look_at" || prop == "follow" || prop == "animation") return 0;
  if (prop.rfind("emission.", 0) == 0) return 1;
  static const char* singles[] = {"fov", "focal_length", "roll", "intensity", "range", "exposure", "bloom", "warp", "fade", "flash",
                                  "star_brightness", "star_distant", "star_distant_speed", "shutter", "brightness", "visible", "animation_time", "animation_speed", "opacity", "progress", "depth",
                                  "width", "start", "reach", "end", "soft_start", "soft_end", "ripple", "core", "size"};
  for (const char* s : singles)
    if (prop == s) return 1;
  (void)object_kind;
  return -1;
}

void apply_number(SceneState& st, const CinematicScene& sc, const std::string& target, const std::vector<float>& v, const Quat* q) {
  const std::size_t dot = target.find('.');
  const std::string who = target.substr(0, dot), prop = target.substr(dot + 1);
  auto v3 = [&] { return Vec3{v[0], v[1], v[2]}; };
  if (who == "camera") {
    SceneCamera& c = st.camera;
    if (prop == "position") c.position = v3();
    else if (prop == "target") c.target = v3();
    else if ((prop == "orientation" || prop == "rotation") && q) { c.orientation = *q; c.turned = true; }
    else if (prop == "fov") c.fov_deg = v[0];
    else if (prop == "focal_length") c.focal_mm = v[0];
    else if (prop == "roll") c.roll_deg = v[0];
    return;
  }
  if (who == "env") {
    SceneEnvironment& e = st.environment;
    if (prop == "exposure") e.exposure = v[0];
    else if (prop == "bloom") e.bloom = v[0];
    else if (prop == "warp") e.warp = v[0];
    else if (prop == "fade") e.fade = v[0];
    else if (prop == "flash") e.flash = v[0];
    else if (prop == "star_brightness") e.star_brightness = v[0];
    else if (prop == "star_distant") e.drift_distant = std::clamp(v[0], 0.0f, 1.0f);
    else if (prop == "star_distant_speed") e.distant_speed = std::clamp(v[0], 0.0f, 1.0f);
    else if (prop == "shutter") e.shutter = std::max(0.0f, v[0]);
    else if (prop == "star_travel") e.star_travel = v3();
    else if (prop == "star_turn" && q) e.star_turn = *q;
    else if (prop == "background") std::copy(v.begin(), v.begin() + 3, e.background);
    else if (prop == "ambient") std::copy(v.begin(), v.begin() + 3, e.ambient);
    return;
  }
  const int li = sc.find_light(who);
  if (li >= 0) {
    SceneLight& l = st.lights[std::size_t(li)];
    if (prop == "intensity") l.intensity = v[0];
    else if (prop == "colour" || prop == "color") std::copy(v.begin(), v.begin() + 3, l.colour);
    else if (prop == "direction") l.direction = v3();
    else if (prop == "position") l.position = v3();
    else if (prop == "range") l.range = v[0];
    return;
  }
  const int oi = sc.find_object(who);
  if (oi < 0) return;
  SceneObject& o = st.objects[std::size_t(oi)];
  if (prop == "position") o.position = v3();
  else if ((prop == "rotation" || prop == "orientation") && q) o.rotation = *q;
  else if (prop == "scale") o.scale = v3();
  else if (prop == "colour" || prop == "color")
    std::copy(v.begin(), v.begin() + 3, o.kind == SceneObject::Kind::Text ? o.text.colour : o.kind == SceneObject::Kind::Beam ? o.beam.colour
                                      : o.kind == SceneObject::Kind::Ray ? o.ray.colour : o.kind == SceneObject::Kind::Fireball ? o.fireball.colour : o.flare.colour);
  else if (prop == "brightness") o.flare.brightness = o.beam.brightness = o.burst.brightness = o.ray.brightness = o.fireball.brightness = o.fire.brightness = v[0];
  else if (prop == "to") o.flare.to = o.ray.to = v3();
  else if (prop == "width") o.beam.width = o.ray.width = v[0];
  else if (prop == "start") o.beam.start = o.ray.start = v[0];
  else if (prop == "reach") o.beam.reach = v[0];
  else if (prop == "end") o.ray.end = v[0];
  else if (prop == "core") o.fireball.core = v[0];
  else if (prop == "size") o.fireball.size = v[0];
  else if (prop == "soft_start") o.ray.soft_start = v[0];
  else if (prop == "soft_end") o.ray.soft_end = v[0];
  else if (prop == "opacity") o.opacity = v[0];
  else if (prop == "ripple") o.ripple.size = v[0];
  else if (prop == "depth") o.text.depth = v[0];
  else if (prop == "progress") o.backdrop.progress = v[0];
  else if (prop == "sun") o.backdrop.sun = v3();
  else if (prop == "visible") o.visible = v[0] >= 0.5f;
  else if (prop == "animation_time") st.animation_time[std::size_t(oi)] = v[0];
  else if (prop == "animation_speed") o.animation_speed = v[0];
  else if (prop.rfind("emission.", 0) == 0) o.emission[prop.substr(9)] = v[0];
}

// The neighbours a spline takes its tangents from. Two keys at the same time are a jump: the curve does not reach across it.
std::size_t before(const std::vector<Key>& ks, std::size_t k) { return k > 0 && ks[k - 1].t < ks[k].t ? k - 1 : k; }
std::size_t after(const std::vector<Key>& ks, std::size_t k) { return k + 1 < ks.size() && ks[k + 1].t > ks[k].t ? k + 1 : k; }

Quat rotation_key(const Key& k, int width) {
  return width == 4 ? normalized(Quat{k.v[0], k.v[1], k.v[2], k.v[3]}) : from_euler_deg(k.v[0], k.v[1], k.v[2]);
}

// A turn that passes through its keys without slowing down at them: Catmull-Rom (tangents by time) on the quaternions.
Quat spline_rotation(const std::vector<Key>& ks, std::size_t k, float u, int width) {
  const std::size_t at[4] = {before(ks, k), k, k + 1, after(ks, k + 1)};
  float p[4][4];
  for (int i = 0; i < 4; ++i) {
    const Quat q = rotation_key(ks[at[i]], width);
    const float v[4] = {q.x, q.y, q.z, q.w};
    float dot = 0;
    for (int c = 0; c < 4; ++c) dot += i > 0 ? v[c] * p[i - 1][c] : 0;
    for (int c = 0; c < 4; ++c) p[i][c] = dot < 0 ? -v[c] : v[c];  // the nearer of the two that mean the same turn
  }
  const float span = float(ks[at[2]].t - ks[at[1]].t);
  const float s1 = span / float(ks[at[2]].t - ks[at[0]].t), s2 = span / float(ks[at[3]].t - ks[at[1]].t);
  float r[4];
  for (int c = 0; c < 4; ++c) {
    const float m1 = (p[2][c] - p[0][c]) * s1, m2 = (p[3][c] - p[1][c]) * s2, d = p[2][c] - p[1][c];
    r[c] = p[1][c] + m1 * u + (3 * d - 2 * m1 - m2) * u * u + (m1 + m2 - 2 * d) * u * u * u;
  }
  return normalized(Quat{r[0], r[1], r[2], r[3]});
}

void apply_text(SceneState& st, const CinematicScene& sc, const std::string& target, const std::string& s) {
  const std::size_t dot = target.find('.');
  const std::string who = target.substr(0, dot), prop = target.substr(dot + 1);
  if (who == "camera") {
    if (prop == "look_at") st.camera.look_at = s;
    else if (prop == "follow") st.camera.follow = s;
    return;
  }
  const int oi = sc.find_object(who);
  if (oi >= 0 && prop == "animation") st.objects[std::size_t(oi)].animation = s;
}

std::string to_utf8(const fs::path& p) {
  const std::u8string u = p.u8string();
  return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

}  // namespace

float ease(Ease e, float u) {
  u = std::clamp(u, 0.0f, 1.0f);
  switch (e) {
    case Ease::Linear: case Ease::Spline: return u;
    case Ease::Step: return 0;
    case Ease::Smooth: return u * u * (3 - 2 * u);
    case Ease::In: return u * u * u;
    case Ease::Out: { const float a = 1 - u; return 1 - a * a * a; }
    case Ease::InOut: return u < 0.5f ? 4 * u * u * u : 1 - std::pow(-2 * u + 2, 3.0f) / 2;
  }
  return u;
}

int CinematicScene::find_object(const std::string& id) const {
  for (std::size_t i = 0; i < objects.size(); ++i)
    if (objects[i].id == id) return int(i);
  return -1;
}
int CinematicScene::find_light(const std::string& id) const {
  for (std::size_t i = 0; i < lights.size(); ++i)
    if (lights[i].id == id) return int(i);
  return -1;
}

Vec3 SceneState::place(const std::string& object, const Vec3& offset) const {
  for (const SceneObject& o : objects)
    if (o.id == object) return o.position + o.rotation.rotate({offset.x * o.scale.x, offset.y * o.scale.y, offset.z * o.scale.z});
  return offset;
}
int CinematicScene::find_shot(const std::string& id) const {
  for (std::size_t i = 0; i < shots.size(); ++i)
    if (shots[i].id == id) return int(i);
  return -1;
}
int CinematicScene::shot_at(double t) const {
  int at = shots.empty() ? -1 : 0;
  for (std::size_t i = 1; i < shots.size(); ++i)
    if (shots[i].from <= t) at = int(i);
  return at;
}
bool CinematicScene::shows_film() const {
  return std::any_of(shots.begin(), shots.end(), [](const SceneShot& s) { return s.film; });
}
int CinematicScene::film_picture(double t, int shot, double spp) const {
  if (spp <= 0) return 0;
  if (shot < 0) shot = shot_at(t);
  const double offset = audio.source == SceneAudio::Source::Film ? audio.offset : 0;
  int k = int(std::floor((t + offset) / spp));
  if (shot >= 0 && std::size_t(shot) < shots.size()) {
    if (std::size_t(shot) + 1 < shots.size()) {
      const SceneShot& next = shots[std::size_t(shot) + 1];
      k = std::min(k, int(std::lround((next.from + next.dissolve + offset) / spp)) - 1);
    }
    k = std::max(k, int(std::lround((shots[std::size_t(shot)].from + offset) / spp)));
  }
  return std::max(k, 0);
}
float CinematicScene::shot_share(int shot, double t) const {
  if (shot <= 0 || std::size_t(shot) >= shots.size()) return 1;
  const SceneShot& s = shots[std::size_t(shot)];
  return s.dissolve > 0 ? float(std::clamp((t - s.from) / s.dissolve, 0.0, 1.0)) : 1.0f;
}

float CinematicScene::largest_scale(const SceneObject& o) const {
  float most = 0;
  for (const Track& t : tracks)
    if (t.target == o.id + ".scale")
      for (const Key& k : t.keys) most = std::max(most, *std::max_element(k.v.begin(), k.v.end()));
  return most > 0 ? most : std::max({o.scale.x, o.scale.y, o.scale.z});
}

bool parse_cinematic(const Json& j, CinematicScene& out, std::vector<std::string>& warnings, std::string& error) {
  const std::string path = out.path;
  out = CinematicScene{};
  out.path = path;
  if (!j.is_object()) { error = "the scene must be an object { ... }"; return false; }
  if (j.str("format") != "openafu-cinematic") warnings.push_back("\"format\" should be \"openafu-cinematic\"");
  out.name = j.str("name", fs::path(utf8_path(path)).stem().string());
  const Json& rep = j["replaces"];
  if (rep.is_string()) out.replaces.push_back(lower(rep.as_string()));
  for (const Json& r : rep.items()) out.replaces.push_back(lower(r.as_string()));
  for (const Json& r : j["stars_behind"].items()) out.stars_behind.push_back(lower(r.as_string()));
  out.aspect = j.str("aspect", "fill");
  if (out.aspect != "fill" && out.aspect != "4:3" && out.aspect != "8:5" && out.aspect != "16:9" && out.aspect != "2.39:1" && out.aspect != "1.85:1")
    warnings.push_back("aspect \"" + out.aspect + "\" unknown (fill, 4:3, 8:5, 16:9, 1.85:1, 2.39:1); using fill");

  for (const Json& o : j["objects"].items()) {
    SceneObject so;
    so.id = o.str("id");
    if (so.id.empty()) { error = "an object without \"id\" (line " + std::to_string(o.line) + ")"; return false; }
    if (out.find_object(so.id) >= 0) { error = "object id \"" + so.id + "\" is used twice"; return false; }
    if (o["planet"].is_object()) {
      so.kind = SceneObject::Kind::Planet;
      const Json& p = o["planet"];
      so.planet.radius = float(p.num("radius", 6000));
      so.planet.texture = p.str("texture");
      so.planet.surface = p.str("surface");
      so.planet.size = std::clamp(int(p.num("size", 2048)), 64, 4096);
      if (p["seed"].is_number()) { const float s = float(p.num("seed", 0)); so.planet.seed = {s * 7.31f, s * -3.17f, s * 5.77f}; }
      if (!so.planet.texture.empty() || !so.planet.surface.empty()) std::fill(so.planet.colour, so.planet.colour + 3, 1.0f);  // (a tint)
      p.vec("colour", so.planet.colour, 3) || p.vec("color", so.planet.colour, 3);
      p.vec("cloud_colour", so.planet.cloud, 3) || p.vec("cloud_color", so.planet.cloud, 3);
      so.planet.features = std::clamp(float(p.num("features", 1)), 0.1f, 20.0f);
      const auto close = [&](const Json& c) {
        if (so.planet.close.size() >= ScenePlanet::kMostClose) {
          warnings.push_back("planet \"" + so.id + "\": more than " + std::to_string(ScenePlanet::kMostClose) + " \"close\" parts");
        } else if (float at[3] = {}; c.vec("at", at, 3) && (at[0] != 0 || at[1] != 0 || at[2] != 0)) {
          so.planet.close.push_back({{at[0], at[1], at[2]}, std::clamp(float(c.num("spread", 20)), 0.01f, 60.0f), std::clamp(int(c.num("size", 4096)), 256, 4096)});
        } else {
          warnings.push_back("planet \"" + so.id + "\": \"close\" needs \"at\", a direction");
        }
      };
      if (const Json& c = p["close"]; c.is_object()) close(c);
      else for (const Json& one : c.items()) close(one);
      if (const Json& l = p["lights"]; l.is_object()) {
        so.planet.lights = float(l.num("brightness", 1));
        so.planet.light_range = std::max(1e-8f, float(l.num("range", 1e-5)));
        l.vec("colour", so.planet.light_colour, 3) || l.vec("color", so.planet.light_colour, 3);
        std::copy(so.planet.light_colour, so.planet.light_colour + 3, so.planet.light_hot);
        l.vec("hot", so.planet.light_hot, 3);
      }
      if (const Json& r = p["ring"]; r.is_object()) {
        so.planet.ring_radius = std::max(1.0f, float(r.num("radius", 3)));
        so.planet.ring_width = float(r.num("width", 0.5));
        so.planet.ring_brightness = float(r.num("brightness", 1));
        if (float a[3] = {}; r.vec("axis", a, 3) && (a[0] != 0 || a[1] != 0 || a[2] != 0)) so.planet.ring_axis = {a[0], a[1], a[2]};
        for (const Json& b : r["bands"].items()) {
          ScenePlanet::Band k;
          k.at = float(b.num("at", 0));
          k.cover = float(b.num("cover", 0));
          b.vec("colour", k.colour, 3) || b.vec("color", k.colour, 3);
          if (!so.planet.ring.empty() && k.at < so.planet.ring.back().at) { error = "planet \"" + so.id + "\": the ring's bands must go from one edge to the other"; return false; }
          if (so.planet.ring.size() < ScenePlanet::kMostBands) so.planet.ring.push_back(k);
        }
        if (so.planet.ring.size() < 2 || so.planet.ring_width <= 0) {
          so.planet.ring.clear();
          warnings.push_back("planet \"" + so.id + "\": a ring needs a \"width\" and two \"bands\" or more");
        }
      }
      if (float sun[3] = {}; p.vec("sun", sun, 3)) so.planet.sun = {sun[0], sun[1], sun[2]};
      so.planet.relief = float(p.num("relief", 1));
      so.planet.detail = float(p.num("detail", 0.5));
      so.planet.atmosphere_density = float(p.num("atmosphere_density", 0.12));
      so.planet.haze = float(p.num("haze", 0.3));
      p.vec("atmosphere", so.planet.atmosphere, 3);
      so.planet.atmosphere_thickness = float(p.num("atmosphere_thickness", 0));
      so.planet.spin_period = float(p.num("spin_period", 0));
      so.planet.light_wrap = float(p.num("night_light", 0.05));
    } else if (o["flare"].is_object()) {
      so.kind = SceneObject::Kind::Flare;
      const Json& f = o["flare"];
      f.vec("colour", so.flare.colour, 3) || f.vec("color", so.flare.colour, 3);
      so.flare.brightness = float(f.num("brightness", 1));
      so.flare.size = float(f.num("size", 0.03));
      so.flare.vertical = float(f.num("vertical", 0.6));
      so.flare.horizontal = float(f.num("horizontal", 0.2));
      so.flare.beam = f.num("beam", 0) > 0;
      so.flare.disc = f.num("disc", 0) > 0;
      so.flare.glow = f.num("glow", 0) > 0;
      read_vec3(f["to"], so.flare.to);
      so.flare.behind = f.num("behind", 0) > 0;
      so.flare.on = f.str("on");
      so.flare.width = float(f.num("width", 8));
      for (const Json& p : f["line"].items()) {  // [x, y, z] or [x, y, z, and the way it faces]
        if (int(so.flare.line.size()) == SceneFlare::kMostLine) break;
        float v[6] = {};
        for (std::size_t k = 0; k < std::min<std::size_t>(6, p.items().size()); ++k) v[k] = float(p.items()[k].as_number());
        so.flare.line.push_back({v[0], v[1], v[2]});
        so.flare.out.push_back({v[3], v[4], v[5]});
      }
    } else if (o["beam"].is_object()) {
      so.kind = SceneObject::Kind::Beam;
      const Json& b = o["beam"];
      so.beam.from = b.str("from");
      so.beam.to = b.str("to");
      read_vec3(b["from_offset"], so.beam.from_offset);
      read_vec3(b["to_offset"], so.beam.to_offset);
      b.vec("colour", so.beam.colour, 3) || b.vec("color", so.beam.colour, 3);
      so.beam.brightness = float(b.num("brightness", 1));
      so.beam.width = float(b.num("width", 4));
      so.beam.spread = float(b.num("spread", 1));
      so.beam.start = float(b.num("start", 0));
      so.beam.reach = float(b.num("reach", 1));
      so.beam.tractor = b.str("style") == "tractor";
    } else if (o["burst"].is_object()) {
      so.kind = SceneObject::Kind::Burst;
      const Json& b = o["burst"];
      so.burst.start = float(b.num("start", 0));
      so.burst.radius = float(b.num("radius", 30));
      so.burst.life = std::max(0.05f, float(b.num("life", 3)));
      so.burst.puffs = std::clamp(int(b.num("puffs", 60)), 0, 400);
      so.burst.sparks = std::clamp(int(b.num("sparks", 400)), 0, 5000);
      so.burst.seed = unsigned(b.num("seed", 1));
      so.burst.brightness = float(b.num("brightness", 1));
      read_vec3(b["drift"], so.burst.drift);
      Vec3 gas{0, 0, 0};
      if (read_vec3(b["colour"], gas)) so.burst.colour[0] = gas.x, so.burst.colour[1] = gas.y, so.burst.colour[2] = gas.z;
    } else if (o["ray"].is_object()) {
      so.kind = SceneObject::Kind::Ray;
      const Json& r = o["ray"];
      r.vec("colour", so.ray.colour, 3) || r.vec("color", so.ray.colour, 3);
      so.ray.brightness = float(r.num("brightness", 1));
      so.ray.width = float(r.num("width", 4));
      so.ray.start = float(r.num("start", 0));
      so.ray.end = float(r.num("end", 1));
      so.ray.soft_start = float(r.num("soft_start", 0));
      so.ray.soft_end = float(r.num("soft_end", 0));
      for (const Json& p : r["path"].items()) {
        Vec3 v;
        if (!read_vec3(p, v)) { error = "ray \"" + so.id + "\": each point of \"path\" needs three numbers"; return false; }
        so.ray.path.push_back(v);
      }
      so.ray.on = r.str("on");
      so.ray.to_on = r.str("to_on", so.ray.on);
      if (!read_vec3(r["to"], so.ray.to)) { error = "ray \"" + so.id + "\" needs \"to\" (three numbers)"; return false; }
    } else if (o["fireball"].is_object()) {
      so.kind = SceneObject::Kind::Fireball;
      const Json& f = o["fireball"];
      f.vec("colour", so.fireball.colour, 3) || f.vec("color", so.fireball.colour, 3);
      so.fireball.brightness = float(f.num("brightness", 1));
      so.fireball.core = float(f.num("core", 0));
      so.fireball.size = float(f.num("size", 0));
      so.fireball.rough = float(f.num("rough", 0.6));
      so.fireball.on = f.str("on");
      if (so.fireball.size <= 0) { error = "fireball \"" + so.id + "\" needs \"size\" (metres)"; return false; }
    } else if (o["fire"].is_object()) {
      so.kind = SceneObject::Kind::Fire;
      const Json& f = o["fire"];
      so.fire.on = f.str("on");
      read_vec3(f["direction"], so.fire.direction);
      if (length(so.fire.direction) <= 0) so.fire.direction = {0, 1, 0};
      so.fire.length = std::max(0.01f, float(f.num("length", 40)));
      so.fire.width = std::max(0.01f, float(f.num("width", 12)));
      so.fire.ball = f.num("ball", 0) > 0;
      so.fire.seed = unsigned(f.num("seed", 1));
      so.fire.speed = float(f.num("speed", 1));
      so.fire.brightness = float(f.num("brightness", 1));
      f.vec("colour", so.fire.colour, 3) || f.vec("color", so.fire.colour, 3);
    } else if (o["sparks"].is_object()) {
      so.kind = SceneObject::Kind::Sparks;
      const Json& f = o["sparks"];
      so.sparks.on = f.str("on");
      for (const Json& p : f["sources"].items()) {
        float v[7] = {0, 0, 0, 0, 1, 0, 40};
        for (std::size_t k = 0; k < std::min<std::size_t>(7, p.items().size()); ++k) v[k] = float(p.items()[k].as_number());
        SceneSparks::Source from{{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, std::max(0.01f, v[6])};
        from.direction = length(from.direction) > 0 ? normalized(from.direction) : Vec3{0, 1, 0};
        so.sparks.sources.push_back(from);
      }
      so.sparks.count = std::clamp(int(f.num("count", 40)), 0, 1000);
      so.sparks.spread = std::clamp(float(f.num("spread", 16)), 0.0f, 80.0f);
      so.sparks.every = std::max(0.2f, float(f.num("every", 3)));
      so.sparks.seed = unsigned(f.num("seed", 1));
      so.sparks.brightness = float(f.num("brightness", 1));
    } else if (o["backdrop"].is_object()) {
      so.kind = SceneObject::Kind::Backdrop;
      const Json& b = o["backdrop"];
      so.backdrop.shader = b.str("shader");
      so.backdrop.progress = float(b.num("progress", 0));
      read_vec3(b["sun"], so.backdrop.sun);
      if (so.backdrop.shader.empty()) { error = "backdrop \"" + so.id + "\" needs \"shader\" (a file in Enhancements/Backdrops)"; return false; }
    } else if (o["text"].is_object()) {
      so.kind = SceneObject::Kind::Text;
      const Json& t = o["text"];
      so.text.font = t.str("font");
      t.vec("colour", so.text.colour, 3) || t.vec("color", so.text.colour, 3);
      if (const Json& sides = t["sides"]; sides.is_object()) {
        so.text.depth = float(sides.num("depth", 0.5));
        sides.vec("colour", so.text.side, 3) || sides.vec("color", so.text.side, 3);
        sides.vec("vanish", so.text.vanish, 2);
      }
      for (const Json& lj : t["lines"].items()) {
        SceneTextLine line;
        line.text = lj.str("text");
        line.glyph = lj.str("glyph");
        line.style = lj.str("style");
        line.size = float(lj.num("size", 0.05));
        line.x = float(lj.num("x", 0));
        line.y = float(lj.num("y", 0.5));
        so.text.lines.push_back(line);
      }
      if (so.text.font.empty() || so.text.lines.empty()) { error = "text \"" + so.id + "\" needs \"font\" (a file in Enhancements/Fonts) and \"lines\""; return false; }
    } else {
      so.model = o.str("model");
      if (so.model.empty()) { error = "object \"" + so.id + "\" needs \"model\" (a ship name), \"planet\", \"flare\", \"beam\", \"burst\", \"ray\", \"fire\", \"sparks\", \"fireball\", \"backdrop\" or \"text\""; return false; }
      so.variant = o.str("variant", "cinematic");
    }
    read_vec3(o["position"], so.position);
    bool found;
    so.rotation = rotation_of(o, found);
    if (o["scale"].is_number()) { const float s = float(o["scale"].as_number()); so.scale = {s, s, s}; }
    else read_vec3(o["scale"], so.scale);
    so.visible = o.flag("visible", true);
    so.opacity = float(o.num("opacity", 1));
    so.shadows = o.flag("shadows", true);
    if (const Json& r = o["ripple"]; r.is_object()) {
      so.ripple.size = float(r.num("size", 0));
      so.ripple.length = float(r.num("length", so.ripple.length));
      so.ripple.period = float(r.num("period", so.ripple.period));
      if (so.ripple.length <= 0 || so.ripple.period <= 0) { error = "object \"" + so.id + "\": a ripple's \"length\" and \"period\" must be above 0"; return false; }
    }
    if (const Json& r = o["transport"]; r.is_object()) {
      so.transport.start = float(r.num("start", 0));
      so.transport.duration = float(r.num("duration", so.transport.duration));
      so.transport.linger = float(r.num("linger", so.transport.linger));
      so.transport.height = float(r.num("height", so.transport.height));
      so.transport.seed = float(r.num("seed", 0));
      read_vec3(r["heart"], so.transport.heart);
      if (so.transport.start < 0 || so.transport.linger <= 0 || so.transport.height <= 0 || so.transport.duration < so.transport.linger + 1) {
        error = "object \"" + so.id + "\": a transport's \"start\" must not be below 0, \"linger\" and \"height\" must be above 0 and \"duration\" at least 1 s longer than \"linger\"";
        return false;
      }
    }
    so.animation = o.str("animation");
    so.animation_speed = float(o.num("animation_speed", 1));
    so.animation_loop = o.flag("animation_loop", true);
    for (const auto& [pat, v] : o["emission"].members()) so.emission[pat] = float(v.as_number(1));
    out.objects.push_back(so);
  }

  for (const Json& l : j["lights"].items()) {
    SceneLight sl;
    sl.id = l.str("id", "light" + std::to_string(out.lights.size()));
    const std::string type = l.str("type", "directional");
    sl.type = type == "point" ? SceneLight::Type::Point : type == "ambient" ? SceneLight::Type::Ambient : SceneLight::Type::Directional;
    if (type != "point" && type != "ambient" && type != "directional") warnings.push_back("light \"" + sl.id + "\": type \"" + type + "\" unknown");
    read_vec3(l["direction"], sl.direction);
    read_vec3(l["position"], sl.position);
    l.vec("colour", sl.colour, 3) || l.vec("color", sl.colour, 3);
    sl.intensity = float(l.num("intensity", 3));
    sl.range = float(l.num("range", 0));
    sl.on = l.str("on");
    sl.shadows = l.flag("shadows", false);
    out.lights.push_back(sl);
  }
  if (out.lights.empty()) {
    SceneLight sun;
    sun.id = "sun";
    sun.shadows = true;
    out.lights.push_back(sun);
  }

  const Json& cam = j["camera"];
  if (cam.is_object()) {
    read_vec3(cam["position"], out.camera.position);
    read_vec3(cam["target"], out.camera.target);
    out.camera.look_at = cam.str("look_at");
    out.camera.follow = cam.str("follow");
    out.camera.orientation = rotation_of(cam, out.camera.turned);
    out.camera.fov_deg = float(cam.num("fov", 40));
    out.camera.focal_mm = float(cam.num("focal_length", 0));
    out.camera.roll_deg = float(cam.num("roll", 0));
    out.camera.frame = float(cam.num("frame", 0));
    out.camera.near_m = float(cam.num("near", 1));
    out.camera.far_m = float(cam.num("far", 2.0e6));
  }

  const Json& env = j["environment"];
  if (env.is_object()) {
    SceneEnvironment& e = out.environment;
    env.vec("background", e.background, 3);
    env.vec("ambient", e.ambient, 3);
    const Json& stars = env["starfield"];
    if (stars.is_object()) {
      e.star_count = int(stars.num("count", 6000));
      e.star_seed = unsigned(stars.num("seed", 1));
      e.star_brightness = float(stars.num("brightness", 1));
      e.star_size = std::clamp(float(stars.num("size", 1)), 0.1f, 4.0f);
      e.star_soft = stars.num("soft", 0) > 0;
      e.drift_count = int(stars.num("drift", 0));
      e.drift_depth = std::max(1.0f, float(stars.num("depth", 20000)));
      e.drift_distant = std::clamp(float(stars.num("distant", 0)), 0.0f, 1.0f);
      e.distant_speed = std::clamp(float(stars.num("distant_speed", 0)), 0.0f, 1.0f);
      e.shutter = std::max(0.0f, float(stars.num("shutter", 1.0 / 30)));
      e.drift_per_warp = float(stars.num("per_warp", 0));
    } else if (stars.is_bool() && !stars.as_bool()) e.star_count = 0;
    e.warp = float(env.num("warp", 0));
    e.exposure = float(env.num("exposure", 1));
    e.bloom = float(env.num("bloom", 1));
  }

  const Json& audio = j["audio"];
  if (audio.is_object()) {
    const std::string src = audio.str("source", "film");
    out.audio.source = src == "file" ? SceneAudio::Source::File : src == "none" ? SceneAudio::Source::None : SceneAudio::Source::Film;
    out.audio.file = audio.str("file");
    out.audio.volume = float(audio.num("volume", 1));
    out.audio.offset = audio.num("offset", 0);
    if (out.audio.source == SceneAudio::Source::File && out.audio.file.empty()) warnings.push_back("audio source \"file\" needs \"file\"");
  }

  for (const Json& s : j["shots"].items()) {
    SceneShot shot;
    shot.id = s.str("id");
    shot.from = s.num("from", 0);
    shot.dissolve = std::max(0.0, s.num("dissolve", 0));
    shot.film = s.flag("film", false);
    if (shot.id.empty()) { error = "a shot without \"id\" (line " + std::to_string(s.line) + ")"; return false; }
    if (out.find_shot(shot.id) >= 0) { error = "shot id \"" + shot.id + "\" is used twice"; return false; }
    if (!out.shots.empty() && shot.from < out.shots.back().from + out.shots.back().dissolve) {
      error = "shot \"" + shot.id + "\" must begin after the one before it has come in";
      return false;
    }
    if (shot.film && shot.dissolve > 0 && !out.shots.empty() && out.shots.back().film) {
      error = "shot \"" + shot.id + "\": the film cannot dissolve into itself";
      return false;
    }
    out.shots.push_back(shot);
  }

  double last = 0;
  for (const Json& tj : j["tracks"].items()) {
    Track tr;
    tr.target = tj.str("target");
    const std::size_t dot = tr.target.find('.');
    if (dot == std::string::npos || dot == 0) { error = "track target \"" + tr.target + "\" must look like \"object.property\" (line " + std::to_string(tj.line) + ")"; return false; }
    const std::string who = tr.target.substr(0, dot), prop = tr.target.substr(dot + 1);
    if (who != "camera" && who != "env" && out.find_object(who) < 0 && out.find_light(who) < 0) {
      error = "track \"" + tr.target + "\": no object or light called \"" + who + "\"";
      return false;
    }
    tr.width = width_of(who, prop, tr.rotation);
    if (tr.width < 0) { error = "track \"" + tr.target + "\": unknown property \"" + prop + "\""; return false; }
    if (const std::string shot = tj.str("shot"); !shot.empty()) {
      tr.shot = out.find_shot(shot);
      if (tr.shot < 0) { error = "track \"" + tr.target + "\": no shot called \"" + shot + "\""; return false; }
    }
    bool ok;
    const Ease def = ease_of(tj.str("ease", "linear"), ok);
    if (!ok) warnings.push_back("track \"" + tr.target + "\": ease \"" + tj.str("ease") + "\" unknown");
    for (const Json& kj : tj["keys"].items()) {
      Key k;
      k.ease = def;
      const Json* val = nullptr;
      if (kj.is_array()) {  // [t, value, "ease"]
        k.t = kj[0].as_number();
        val = &kj[1];
        if (kj[2].is_string()) k.ease = ease_of(kj[2].as_string(), ok);
      } else {
        k.t = kj.num("t", 0);
        val = &kj["v"];
        if (kj["ease"].is_string()) k.ease = ease_of(kj["ease"].as_string(), ok);
      }
      if (tr.width == 0) {
        if (!val->is_string()) { error = "track \"" + tr.target + "\": key at " + std::to_string(k.t) + " s needs a text value"; return false; }
        k.s = val->as_string();
        k.ease = Ease::Step;
      } else if (val->is_number()) {
        k.v.assign(std::size_t(tr.width), float(val->as_number()));  // "scale": 2 -> 2, 2, 2
        if (tr.width > 1 && prop != "scale") { error = "track \"" + tr.target + "\": key at " + std::to_string(k.t) + " s needs " + std::to_string(tr.width) + " numbers"; return false; }
      } else if (val->is_array() && int(val->size()) == tr.width) {
        for (const Json& x : val->items()) k.v.push_back(float(x.as_number()));
      } else {
        error = "track \"" + tr.target + "\": key at " + std::to_string(k.t) + " s needs " + std::to_string(tr.width) + " number(s)";
        return false;
      }
      if (!tr.keys.empty() && k.t < tr.keys.back().t) { error = "track \"" + tr.target + "\": keys must be in time order"; return false; }
      last = std::max(last, k.t);
      tr.keys.push_back(std::move(k));
    }
    if (tr.keys.empty()) { warnings.push_back("track \"" + tr.target + "\" has no keys"); continue; }
    out.tracks.push_back(std::move(tr));
  }

  // "film": [[316, 471], ...]: the original film's pictures from the first number up to (not including) the second
  for (const Json& p : j["film"].items()) {
    const double a = p[0].as_number(-1), b = p[1].as_number(-1);
    if (!p.is_array() || p.size() != 2 || a < 0 || b <= a || a != std::floor(a) || b != std::floor(b)) {
      error = "\"film\" needs pairs of the original's picture numbers, [first, the one after the last] (line " + std::to_string(p.line) + ")";
      return false;
    }
    const FilmPassage f{a * kFilmFrame, b * kFilmFrame};
    if (!out.film.empty() && f.from < out.film.back().to) { error = "\"film\": the passages must be in order and apart (line " + std::to_string(p.line) + ")"; return false; }
    last = std::max(last, f.to);
    out.film.push_back(f);
  }
  if (!out.film.empty() && (out.audio.source != SceneAudio::Source::Film || out.audio.offset != 0))
    warnings.push_back("\"film\" passages without the film's own sound from its start: picture and sound may not belong together");

  for (const Json& ej : j["events"].items()) {
    SceneEvent ev;
    ev.t = ej.num("t", 0);
    ev.type = ej.str("type");
    ev.params = ej;
    if (ev.type.empty()) warnings.push_back("an event at " + std::to_string(ev.t) + " s has no \"type\"");
    last = std::max(last, ev.t);
    out.events.push_back(ev);
  }
  std::stable_sort(out.events.begin(), out.events.end(), [](const SceneEvent& a, const SceneEvent& b) { return a.t < b.t; });

  out.duration = j.num("duration", last);
  if (out.duration <= 0) { error = "the scene has no length (set \"duration\" in seconds)"; return false; }
  for (const SceneEvent& e : out.events)  // (a dissolve may keep the end of the shot before after the scene's own)
    if (e.type == "dissolve" && e.params.num("before", -1) >= out.duration) last = out.duration;
  if (last > out.duration + 1e-6) warnings.push_back("keys or events after the end (" + std::to_string(last) + " s > duration)");
  for (const SceneObject& o : out.objects)
    for (const std::string* end : {&o.beam.from, &o.beam.to, &o.fire.on, &o.sparks.on})
      if (end->size() && out.find_object(*end) < 0) { error = "object \"" + o.id + "\": no object called \"" + *end + "\""; return false; }
  for (const SceneObject& o : out.objects)
    if (o.flare.on.size() && out.find_object(o.flare.on) < 0) { error = "flare \"" + o.id + "\": no object called \"" + o.flare.on + "\""; return false; }
  for (const SceneObject& o : out.objects)
    for (const std::string& on : {o.ray.on, o.ray.to_on})
      if (on.size() && out.find_object(on) < 0) { error = "ray \"" + o.id + "\": no object called \"" + on + "\""; return false; }
  for (const SceneObject& o : out.objects)
    if (o.fireball.on.size() && out.find_object(o.fireball.on) < 0) { error = "fireball \"" + o.id + "\": no object called \"" + o.fireball.on + "\""; return false; }
  for (const SceneLight& l : out.lights)
    if (l.on.size() && out.find_object(l.on) < 0) { error = "light \"" + l.id + "\": no object called \"" + l.on + "\""; return false; }
  if (out.camera.follow.size() && out.find_object(out.camera.follow) < 0) warnings.push_back("camera follows unknown object \"" + out.camera.follow + "\"");
  if (out.camera.look_at.size() && out.find_object(out.camera.look_at) < 0) warnings.push_back("camera looks at unknown object \"" + out.camera.look_at + "\"");
  return true;
}

bool read_cinematic(const std::string& path, CinematicScene& out, std::vector<std::string>& warnings, std::string& error) {
  Json j;
  if (!Json::parse_file(path, j, error)) return false;
  out.path = path;
  if (!parse_cinematic(j, out, warnings, error)) { error = path + ": " + error; return false; }
  return true;
}

void StarTravel::step(float warp, double seconds) {
  if (seconds <= 0) return;
  // a critically damped spring, worked out exactly: the same path at any frame rate
  constexpr double kPull = 2.6;
  const double off = double(speed) - warp, push = (rate + kPull * off) * seconds, left = std::exp(-kPull * seconds);
  const float before = speed;
  speed = std::max(0.0f, float(warp + (off + push) * left));
  rate = float((rate - kPull * push) * left);
  distance += 0.5 * (double(before) + speed) * seconds;
}

bool CinematicScene::shows_film(double t) const {
  for (const FilmPassage& f : film)
    if (t >= f.from && t < f.to) return true;
  return false;
}

double shutter_open(const CinematicScene& sc, double t, double shutter, int shot) {
  double from = std::max(0.0, t - (shutter < 0 ? double(sc.environment.shutter) : shutter));
  if (shot < 0) shot = sc.shot_at(t);
  if (shot > 0) from = std::max(from, std::min(t, sc.shots[std::size_t(shot)].from));
  for (const SceneEvent& e : sc.events)
    if (e.type == "cut" && e.t <= t) from = std::max(from, e.t);
  for (const FilmPassage& f : sc.film)
    if (f.to <= t) from = std::max(from, f.to);
  return from;
}

void evaluate(const CinematicScene& sc, double t, SceneState& st, int shot) {
  if (shot < 0) shot = sc.shot_at(t);
  st.t = t;
  st.objects = sc.objects;
  st.lights = sc.lights;
  st.camera = sc.camera;
  st.environment = sc.environment;
  st.animation_time.assign(sc.objects.size(), 0.0f);
  for (std::size_t i = 0; i < sc.objects.size(); ++i) st.animation_time[i] = float(t) * sc.objects[i].animation_speed;

  for (const Track& tr : sc.tracks) {
    if (tr.shot >= 0 && tr.shot != shot) continue;
    const auto& ks = tr.keys;
    std::size_t k = 0;
    while (k + 1 < ks.size() && ks[k + 1].t <= t) ++k;
    if (tr.width == 0) {
      if (t >= ks[0].t || k > 0) apply_text(st, sc, tr.target, ks[k].s);
      else apply_text(st, sc, tr.target, ks[0].s);
      continue;
    }
    std::vector<float> v(std::size_t(tr.width));
    Quat q;
    if (t <= ks.front().t || ks.size() == 1 || k + 1 >= ks.size()) {
      const Key& key = t <= ks.front().t ? ks.front() : ks[std::min(k, ks.size() - 1)];
      v = key.v;
      if (tr.rotation) q = tr.width == 4 ? normalized(Quat{v[0], v[1], v[2], v[3]}) : from_euler_deg(v[0], v[1], v[2]);
    } else {
      const Key& a = ks[k];
      const Key& b = ks[k + 1];
      const float span = float(b.t - a.t);
      const float u0 = span > 0 ? float((t - a.t) / span) : 1.0f;
      if (b.ease == Ease::Step) {
        v = a.v;
      } else if (b.ease == Ease::Spline && !tr.rotation) {
        const Key& p0 = ks[before(ks, k)];
        const Key& p3 = ks[after(ks, k + 1)];
        // tangents by time, so the speed stays even where the keys are not evenly spaced
        const float u = u0, u2 = u * u, u3 = u2 * u;
        const float s1 = span / float(b.t - p0.t), s2 = span / float(p3.t - a.t);
        for (int c = 0; c < tr.width; ++c) {
          const float P0 = p0.v[std::size_t(c)], P1 = a.v[std::size_t(c)], P2 = b.v[std::size_t(c)], P3 = p3.v[std::size_t(c)];
          const float m1 = (P2 - P0) * s1, m2 = (P3 - P1) * s2;
          v[std::size_t(c)] = P1 + m1 * u + (3 * (P2 - P1) - 2 * m1 - m2) * u2 + (2 * (P1 - P2) + m1 + m2) * u3;
        }
      } else {
        const float u = b.ease == Ease::Spline ? ease(Ease::Smooth, u0) : ease(b.ease, u0);
        for (int c = 0; c < tr.width; ++c) v[std::size_t(c)] = a.v[std::size_t(c)] + (b.v[std::size_t(c)] - a.v[std::size_t(c)]) * u;
        if (tr.rotation) {
          const Quat qa = tr.width == 4 ? normalized(Quat{a.v[0], a.v[1], a.v[2], a.v[3]}) : from_euler_deg(a.v[0], a.v[1], a.v[2]);
          const Quat qb = tr.width == 4 ? normalized(Quat{b.v[0], b.v[1], b.v[2], b.v[3]}) : from_euler_deg(b.v[0], b.v[1], b.v[2]);
          q = slerp(qa, qb, u);
          if (b.ease == Ease::Spline) q = spline_rotation(ks, k, u0, tr.width);
        }
      }
      if (tr.rotation && b.ease == Ease::Step) q = tr.width == 4 ? normalized(Quat{v[0], v[1], v[2], v[3]}) : from_euler_deg(v[0], v[1], v[2]);
    }
    apply_number(st, sc, tr.target, v, tr.rotation ? &q : nullptr);
  }

  // the camera
  const SceneCamera& c = st.camera;
  const int follow = sc.find_object(c.follow), look = sc.find_object(c.look_at);
  Vec3 up{0, 1, 0};
  if (follow >= 0) {
    const SceneObject& f = st.objects[std::size_t(follow)];
    st.eye = f.position + f.rotation.rotate(c.position);
    st.look = look >= 0 ? st.objects[std::size_t(look)].position + c.target : f.position + f.rotation.rotate(c.target);
    up = f.rotation.rotate(up);
  } else {
    st.eye = c.position;
    st.look = look >= 0 ? st.objects[std::size_t(look)].position + c.target : c.target;
  }
  if (c.turned) {
    const Quat q = follow >= 0 ? st.objects[std::size_t(follow)].rotation * c.orientation : c.orientation;
    st.look = st.eye + q.rotate({0, 0, 1000});
    st.up = q.rotate({0, 1, 0});
  }
  const Vec3 dir = normalized(st.look - st.eye);
  if (c.turned) up = st.up;
  else if (c.roll_deg != 0) up = Quat::axis_angle(dir, c.roll_deg * kDeg).rotate(up);
  st.up = up;
  st.fov_deg = c.focal_mm > 0 ? 2.0f * std::atan(24.0f / (2.0f * c.focal_mm)) / kDeg : c.fov_deg;
}

float framed_fov(const SceneState& st, float aspect) {
  if (st.camera.frame <= 0 || aspect <= 0 || aspect >= st.camera.frame) return st.fov_deg;
  return 2 * std::atan(std::tan(st.fov_deg * kDeg / 2) * st.camera.frame / aspect) / kDeg;
}

void events_between(const CinematicScene& scene, double from, double to, std::vector<const SceneEvent*>& out) {
  out.clear();
  for (const SceneEvent& e : scene.events)
    if (e.t > from && e.t <= to) out.push_back(&e);
}

void CinematicLibrary::scan(const std::string& root) {
  *this = CinematicLibrary{};
  std::error_code ec;
  const fs::path dir = utf8_path(root) / "Cinematics";
  if (!fs::is_directory(dir, ec)) return;
  std::vector<fs::path> files;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (e.is_regular_file(ec) && lower(e.path().extension().string()) == ".json") files.push_back(e.path());
  std::sort(files.begin(), files.end());
  std::vector<std::pair<std::string, std::string>> skies;  // picture, scene
  for (const fs::path& f : files) {
    CinematicScene s;
    std::vector<std::string> warn;
    std::string err;
    const std::string p = to_utf8(f);
    if (!read_cinematic(p, s, warn, err)) { messages.push_back(err); continue; }
    for (const std::string& w : warn) messages.push_back(to_utf8(f.filename()) + ": " + w);
    std::vector<std::string> films = s.replaces;
    if (films.empty()) films.push_back(lower(f.stem().string()) + ".fvf");  // warpout1.json -> warpout1.fvf
    for (const std::string& film : films) {
      if (by_film.count(film)) messages.push_back(film + " is replaced by two scenes; " + by_film[film] + " is used");
      else by_film[film] = p;
    }
    for (const std::string& picture : s.stars_behind) skies.emplace_back(picture, p);
  }
  for (const auto& [picture, scene] : skies)  // (a scene of the picture's own comes first)
    if (by_film.emplace(picture, scene).second) sky_only.insert(picture);
}

bool CinematicLibrary::only_sky(const std::string& picture) const { return sky_only.count(lower(picture)) != 0; }

std::string CinematicLibrary::for_film(const std::string& film) const {
  const auto it = by_film.find(lower(film));
  return it == by_film.end() ? std::string() : it->second;
}

}  // namespace afu::enhance
