// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/enhance/asset_check.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "afu/enhance/cinematic.h"
#include "afu/enhance/lettering.h"
#include "afu/enhance/model_asset.h"
#include "afu/enhance/ship_config.h"

namespace afu::enhance {

namespace fs = std::filesystem;

namespace {

std::string fmt_count(std::size_t n) {
  std::string s = std::to_string(n);
  for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(std::size_t(i), ",");
  return s;
}
std::string mb(std::size_t bytes) {
  char b[32];
  std::snprintf(b, sizeof b, "%.1f MB", double(bytes) / (1024.0 * 1024.0));
  return b;
}
std::string to_utf8(const fs::path& p) {
  const std::u8string u = p.u8string();
  return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

// The reserved names of the asset contract (section "Reserved names").
const char* kReservedGroups[] = {"Nacelle_P", "Nacelle_S", "Bussard_P", "Bussard_S", "Deflector", "Impulse_Main",
                                 "Impulse_Saucer*", "Windows*", "NavLight_*", "Strobe*", "ShuttleBay*", "Tractor*"};
const char* kReservedAttachments[] = {"Phaser", "Torpedo", "Tractor", "Engine", "Shield", "Damage", "Shuttle"};

}  // namespace

std::string CheckReport::text() const {
  std::string out;
  for (const CheckLine& l : lines) {
    out += l.level == CheckLine::Level::Error ? "ERROR    " : l.level == CheckLine::Level::Warning ? "warning  " : "         ";
    out += l.text;
    out += '\n';
  }
  out += std::to_string(errors) + " error(s), " + std::to_string(warnings) + " warning(s)\n";
  return out;
}

void check_model_file(const std::string& glb, const std::string& variant, CheckReport& r, float expected_length_m) {
  ModelAsset m;
  std::string err;
  LoadOptions opt;
  r.info("model " + glb + (variant.empty() ? "" : " (" + variant + ")"));
  if (!load_model(glb, m, opt, err)) { r.error(err); return; }
  if (!m.generator.empty()) r.info("  made by " + m.generator);
  for (const std::string& w : m.warnings) r.warn("  " + w);
  const Vec3 size = m.max - m.min;
  char b[200];
  std::snprintf(b, sizeof b, "  size %.1f m wide (X), %.1f m high (Y), %.1f m long (Z); centre of the box %.1f, %.1f, %.1f", size.x, size.y,
                size.z, (m.min.x + m.max.x) / 2, (m.min.y + m.max.y) / 2, (m.min.z + m.max.z) / 2);
  r.info(b);
  if (size.x > size.z * 1.6f) r.warn("  much wider than long: is the bow pointing along +Z? (Blender: the bow towards -Y, exported with +Y Up)");
  if (size.y > size.z * 1.2f && size.y > size.x) r.warn("  taller than long: was the model exported with Z up? (tick +Y Up in Blender's export)");
  if (expected_length_m > 0 && size.z > 0) {
    const float ratio = size.z / expected_length_m;
    if (ratio < 0.95f || ratio > 1.05f) {
      std::snprintf(b, sizeof b, "  length %.1f m differs from the ship's length_m %.1f m (scale %.3f): check Blender's unit scale", size.z, expected_length_m, ratio);
      r.warn(b);
    }
  }
  if (size.z < 1.0f && size.z > 0) r.warn("  under a metre long: the model is probably in the wrong units (1 Blender unit must be 1 metre)");
  r.info("  " + fmt_count(m.stats.triangles) + " triangles in all, " + fmt_count(m.stats.vertices) + " vertices, " + std::to_string(m.stats.primitives) +
         " parts, " + std::to_string(m.materials.size()) + " materials, " + std::to_string(m.images.size()) + " textures");
  for (const Lod& l : m.lods) {
    r.info("  " + l.name + ": " + fmt_count(l.triangles) + " triangles");
  }
  const std::size_t lod0 = m.lods.empty() ? 0 : m.lods[0].triangles;
  if (variant == "tactical" && lod0 > 50000) r.warn("  tactical LOD0 has " + fmt_count(lod0) + " triangles; the target is 15,000-25,000");
  if (variant == "cinematic" && lod0 > 800000) r.warn("  cinematic LOD0 has " + fmt_count(lod0) + " triangles; the target is 200,000-400,000");
  int max_tex = 0;
  for (const Image& im : m.images) {
    max_tex = std::max({max_tex, im.width, im.height});
    r.info("  texture \"" + im.name + "\" " + std::to_string(im.width) + "x" + std::to_string(im.height) + (im.srgb ? " colour (sRGB)" : " data (linear)"));
  }
  if (variant == "tactical" && max_tex > 2048) r.warn("  tactical textures should be 1K-2K (largest is " + std::to_string(max_tex) + ")");
  if (max_tex > 4096) r.warn("  textures above 4K (" + std::to_string(max_tex) + ") are not useful and cost memory");
  r.info("  graphics memory about " + mb(m.stats.texture_bytes + m.stats.geometry_bytes) + " (textures " + mb(m.stats.texture_bytes) + ")");
  for (const Material& mt : m.materials) {
    std::string d = "  material \"" + mt.name + "\"";
    if (!mt.emission_group.empty()) d += " glows as group \"" + mt.emission_group + "\"";
    if (mt.alpha == AlphaMode::Mask) d += ", cut-out";
    if (mt.alpha == AlphaMode::Blend) d += ", see-through";
    if (mt.unlit) d += ", unlit";
    r.info(d);
  }
  std::string groups;
  for (const std::string& g : m.emission_groups) groups += (groups.empty() ? "" : ", ") + g;
  r.info("  emission groups: " + (groups.empty() ? std::string("none") : groups));
  if (variant.size()) {
    std::string missing;
    for (const char* pat : kReservedGroups) {
      bool any = false;
      for (const std::string& g : m.emission_groups) any |= name_matches(pat, g);
      if (!any) missing += (missing.empty() ? "" : ", ") + std::string(pat);
    }
    if (!missing.empty()) r.info("  reserved emission groups not in this model (fine for ships without them): " + missing);
  }
  r.info("  attachment points: " + std::to_string(m.attachments.size()));
  for (const Attachment& a : m.attachments) {
    std::snprintf(b, sizeof b, "    %s at %.1f, %.1f, %.1f pointing %.2f, %.2f, %.2f", a.name.c_str(), a.position.x, a.position.y, a.position.z,
                  a.direction.x, a.direction.y, a.direction.z);
    r.info(b);
  }
  if (variant.size()) {
    std::string missing;
    for (const char* k : kReservedAttachments)
      if (std::none_of(m.attachments.begin(), m.attachments.end(), [&](const Attachment& a) { return a.kind == k; })) missing += (missing.empty() ? "" : ", ") + std::string(k);
    if (!missing.empty()) r.info("  no attachment points of kind: " + missing);
  }
  for (const Animation& a : m.animations) {
    std::snprintf(b, sizeof b, "  animation \"%s\": %.2f s, %zu channel(s)", a.name.c_str(), a.duration, a.channels.size());
    r.info(b);
  }
}

void check_ship_file(const std::string& ship_json, CheckReport& r) {
  ShipConfig s;
  std::vector<std::string> warn;
  std::string err;
  r.info("ship " + ship_json);
  if (!read_ship_config(ship_json, s, warn, err)) { r.error(err); return; }
  for (const std::string& w : warn) r.warn("  " + w);
  std::string rep;
  for (const std::string& x : s.replaces) rep += (rep.empty() ? "" : ", ") + x;
  r.info("  \"" + s.name + "\" replaces: " + (rep.empty() ? std::string("nothing in combat (cinematics only)") : rep));
  static const char* originals[] = {"enterprs.3dv", "romulan.3dv", "klingon.3dv", "klingon2.3dv", "garidian.3dv", "ferengi.3dv", "chodak.3dv",
                                    "probe.3dv", "shuttle.3dv", "starbase.3dv"};
  for (const std::string& x : s.replaces)
    if (std::find_if(std::begin(originals), std::end(originals), [&](const char* o) { return x == o; }) == std::end(originals))
      r.warn("  \"" + x + "\" is not one of the game's ship models (" + std::string("enterprs.3dv, romulan.3dv, klingon.3dv, ...") + ")");
  for (const auto& [name, v] : s.variants) {
    const std::string p = to_utf8(utf8_path(s.folder) / utf8_path(v.file));
    if (fs::exists(utf8_path(p))) check_model_file(p, name, r, s.length_m);
    else r.error("  variant \"" + name + "\": " + v.file + " is missing");
  }
}

void check_scene_file(const std::string& scene_json, const EnhancementLibrary* lib, CheckReport& r) {
  CinematicScene sc;
  std::vector<std::string> warn;
  std::string err;
  r.info("scene " + scene_json);
  if (!read_cinematic(scene_json, sc, warn, err)) { r.error(err); return; }
  for (const std::string& w : warn) r.warn("  " + w);
  char b[160];
  std::snprintf(b, sizeof b, "  \"%s\": %.2f s, %zu object(s), %zu light(s), %zu track(s), %zu event(s)", sc.name.c_str(), sc.duration, sc.objects.size(),
                sc.lights.size(), sc.tracks.size(), sc.events.size());
  r.info(b);
  std::string rep;
  for (const std::string& x : sc.replaces) rep += (rep.empty() ? "" : ", ") + x;
  r.info("  replaces: " + (rep.empty() ? fs::path(utf8_path(scene_json)).stem().string() + ".fvf (from the file name)" : rep));
  const fs::path root = fs::path(utf8_path(scene_json)).parent_path().parent_path();
  for (const SceneObject& o : sc.objects) {
    if (o.kind == SceneObject::Kind::Backdrop && !fs::exists(root / "Backdrops" / utf8_path(o.backdrop.shader)))
      r.error("  backdrop \"" + o.id + "\": no " + o.backdrop.shader + " in Enhancements/Backdrops");
    if (o.kind == SceneObject::Kind::Text) {
      Lettering letters;
      if (!read_lettering(to_utf8(root / "Fonts" / utf8_path(o.text.font)), letters, err)) r.error("  " + err);
      else if (const std::string c = missing_glyph(letters, o.text.lines); !c.empty())
        r.error("  text \"" + o.id + "\": " + o.text.font + " has no \"" + c + "\"");
    }
  }
  if (lib)
    for (const SceneObject& o : sc.objects)
      if (o.kind == SceneObject::Kind::Model && !lib->by_name(o.model) && !fs::exists(utf8_path(o.model)))
        r.error("  object \"" + o.id + "\": no ship \"" + o.model + "\" in Enhancements/Models");
}

void check_enhancements(const std::string& root, CheckReport& r) {
  EnhancementLibrary lib;
  lib.scan(root);
  r.info("Enhancements folder " + root + ": " + std::to_string(lib.ships.size()) + " ship(s)");
  for (const std::string& m : lib.messages) r.warn(m);
  for (const auto& [orig, i] : lib.by_original) r.info("  " + orig + " -> " + lib.ships[std::size_t(i)].name);
  for (const ShipConfig& s : lib.ships) check_ship_file(to_utf8(utf8_path(s.folder) / "ship.json"), r);
  CinematicLibrary cl;
  cl.scan(root);
  for (const std::string& m : cl.messages) r.warn(m);
  std::error_code ec;
  const fs::path cin = utf8_path(root) / "Cinematics";
  if (fs::is_directory(cin, ec))
    for (const auto& e : fs::directory_iterator(cin, ec))
      if (lower(e.path().extension().string()) == ".json") check_scene_file(to_utf8(e.path()), &lib, r);
}

void check_path(const std::string& path, CheckReport& r) {
  std::error_code ec;
  const fs::path p = utf8_path(path);
  if (fs::is_directory(p, ec)) {
    if (fs::exists(p / "ship.json", ec)) check_ship_file(to_utf8(p / "ship.json"), r);
    else check_enhancements(path, r);
    return;
  }
  const std::string ext = lower(p.extension().string());
  if (ext == ".glb" || ext == ".gltf") check_model_file(path, "", r);
  else if (lower(p.filename().string()) == "ship.json") check_ship_file(path, r);
  else if (ext == ".json") {
    EnhancementLibrary lib;
    lib.scan(to_utf8(p.parent_path().parent_path()));
    check_scene_file(path, &lib, r);
  } else r.error(path + ": not a folder, .glb, ship.json or scene .json");
}

}  // namespace afu::enhance
