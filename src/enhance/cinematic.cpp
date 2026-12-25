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
      prop == "background" || prop == "ambient" || prop == "scale" || prop == "sun" || prop == "star_travel")
    return 3;
  if (prop == "rotation") { rotation = true; return 3; }
  if (prop == "orientation") { rotation = true; return 4; }
  if (prop == "look_at" || prop == "follow" || prop == "animation") return 0;
  if (prop.rfind("emission.", 0) == 0) return 1;
  static const char* singles[] = {"fov", "focal_length", "roll", "intensity", "range", "exposure", "bloom", "warp", "fade", "flash",
                                  "star_brightness", "brightness", "visible", "animation_time", "animation_speed", "opacity", "progress"};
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
    else if (prop == "star_travel") e.star_travel = v3();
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
  else if (prop == "colour" || prop == "color") std::copy(v.begin(), v.begin() + 3, o.kind == SceneObject::Kind::Text ? o.text.colour : o.flare.colour);
  else if (prop == "brightness") o.flare.brightness = v[0];
  else if (prop == "opacity") o.opacity = v[0];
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
  out.aspect = j.str("aspect", "fill");
  if (out.aspect != "fill" && out.aspect != "4:3" && out.aspect != "16:9" && out.aspect != "2.39:1" && out.aspect != "1.85:1")
    warnings.push_back("aspect \"" + out.aspect + "\" unknown (fill, 4:3, 16:9, 1.85:1, 2.39:1); using fill");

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
      p.vec("colour", so.planet.colour, 3) || p.vec("color", so.planet.colour, 3);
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
      if (so.model.empty()) { error = "object \"" + so.id + "\" needs \"model\" (a ship name), \"planet\", \"flare\", \"backdrop\" or \"text\""; return false; }
      so.variant = o.str("variant", "cinematic");
    }
    read_vec3(o["position"], so.position);
    bool found;
    so.rotation = rotation_of(o, found);
    if (o["scale"].is_number()) { const float s = float(o["scale"].as_number()); so.scale = {s, s, s}; }
    else read_vec3(o["scale"], so.scale);
    so.visible = o.flag("visible", true);
    so.opacity = float(o.num("opacity", 1));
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
      e.drift_count = int(stars.num("drift", 0));
      e.drift_depth = std::max(1.0f, float(stars.num("depth", 20000)));
      e.shutter = std::max(0.0f, float(stars.num("shutter", 1.0 / 30)));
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
  if (last > out.duration + 1e-6) warnings.push_back("keys or events after the end (" + std::to_string(last) + " s > duration)");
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

double shutter_open(const CinematicScene& sc, double t) {
  double from = std::max(0.0, t - double(sc.environment.shutter));
  for (const SceneEvent& e : sc.events)
    if (e.type == "cut" && e.t <= t) from = std::max(from, e.t);
  return from;
}

void evaluate(const CinematicScene& sc, double t, SceneState& st) {
  st.t = t;
  st.objects = sc.objects;
  st.lights = sc.lights;
  st.camera = sc.camera;
  st.environment = sc.environment;
  st.animation_time.assign(sc.objects.size(), 0.0f);
  for (std::size_t i = 0; i < sc.objects.size(); ++i) st.animation_time[i] = float(t) * sc.objects[i].animation_speed;

  for (const Track& tr : sc.tracks) {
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
  }
}

std::string CinematicLibrary::for_film(const std::string& film) const {
  const auto it = by_film.find(lower(film));
  return it == by_film.end() ? std::string() : it->second;
}

}  // namespace afu::enhance
