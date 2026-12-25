// SPDX-License-Identifier: GPL-3.0-or-later
// Enhancement assets: JSON, glTF loading (the procedural test ship and damaged files), ship.json,
// the Enhancements folder scan and the cinematic timeline. No game files or graphics card needed.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>

#include "afu/enhance/asset_check.h"
#include "afu/enhance/cinematic.h"
#include "afu/enhance/lettering.h"
#include "afu/enhance/image_io.h"
#include "afu/enhance/json.h"
#include "afu/enhance/model_asset.h"
#include "afu/enhance/ship_config.h"
#include "afu/enhance/test_ship.h"

using namespace afu::enhance;

static int failures = 0, checks = 0;
#define CHECK(c)                                                                 \
  do {                                                                           \
    ++checks;                                                                    \
    if (!(c)) { ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } \
  } while (0)
static bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

static std::vector<std::uint8_t> glb_of(const std::string& json_in, const std::vector<std::uint8_t>& bin) {
  std::string json = json_in;
  while (json.size() % 4) json += ' ';
  std::vector<std::uint8_t> b = bin;
  while (b.size() % 4) b.push_back(0);
  std::vector<std::uint8_t> out;
  auto u32 = [&](std::uint32_t v) { for (int k = 0; k < 4; ++k) out.push_back(std::uint8_t(v >> (8 * k))); };
  u32(0x46546C67); u32(2); u32(std::uint32_t(12 + 8 + json.size() + (b.empty() ? 0 : 8 + b.size())));
  u32(std::uint32_t(json.size())); u32(0x4E4F534A);
  out.insert(out.end(), json.begin(), json.end());
  if (!b.empty()) { u32(std::uint32_t(b.size())); u32(0x004E4942); out.insert(out.end(), b.begin(), b.end()); }
  return out;
}

static void json_tests() {
  Json j;
  std::string err;
  CHECK(Json::parse("{\"a\": [1, 2.5, -3e2], \"b\": {\"c\": \"x\\u00e9\"}, // note\n \"d\": true, /* x */ \"e\": null}", j, err));
  CHECK(j["a"].size() == 3 && near(float(j["a"][2].as_number()), -300));
  CHECK(j["b"]["c"].as_string() == "x\xc3\xa9");
  CHECK(j["d"].as_bool() && j["e"].is_null() && j["missing"].is_null());
  CHECK(!Json::parse("{\"a\": 1,\n \"b\" 2}", j, err));
  CHECK(err.find("line 2") != std::string::npos);
  CHECK(!Json::parse("{\"a\": 1, \"a\": 2}", j, err));
  CHECK(!Json::parse("[1, 2", j, err));
  CHECK(Json::parse("\xef\xbb\xbf{\"bom\": 1}", j, err) && j["bom"].as_number() == 1);
  Json back;
  CHECK(Json::parse(Json::parse("{\"k\":[1,\"two\",false]}", j, err) ? j.dump() : "", back, err) && back["k"][1].as_string() == "two");
}

static void model_tests() {
  ModelAsset m;
  std::string err;
  LoadOptions opt;
  const auto glb = make_test_ship_glb();
  CHECK(load_model_memory(glb, "test.glb", m, opt, err));
  if (!err.empty()) std::fprintf(stderr, "%s\n", err.c_str());
  CHECK(m.lods.size() == 3);
  CHECK(m.lods[0].triangles > m.lods[1].triangles && m.lods[1].triangles > m.lods[2].triangles);
  CHECK(m.attachments.size() == 12);
  CHECK(m.emission_groups.count("Nacelle_P") && m.emission_groups.count("Windows") && m.emission_groups.count("Strobe"));
  CHECK(m.animations.size() == 1 && m.animations[0].name == "Bussard_Spin" && near(m.animations[0].duration, 2));
  CHECK(m.images.size() == 5);
  bool srgb_ok = true;
  for (const Image& im : m.images) {
    if (im.name == "hull_basecolor" || im.name == "windows_emission") srgb_ok &= im.srgb;
    if (im.name == "hull_orm" || im.name == "hull_normal") srgb_ok &= !im.srgb;
    srgb_ok &= im.width == 256 || im.width == 64;
  }
  CHECK(srgb_ok);
  // the bow is +Z: the saucer reaches about z = 350, the nacelles' ends about z = -290
  CHECK(m.max.z > 340 && m.max.z < 360 && m.min.z < -280 && m.min.z > -300);
  CHECK(m.max.x > 230 && m.min.x < -230);
  const Attachment* fwd = m.find_attachment("AP_Torpedo_Fwd");
  CHECK(fwd && near(fwd->direction.z, 1) && near(fwd->direction.y, 0) && fwd->kind == "Torpedo" && fwd->label == "Fwd");
  const Attachment* nac = m.find_attachment("AP_Engine_Nacelle_P");
  CHECK(nac && nac->position.x > 100 && near(nac->direction.z, -1));  // port is +X
  bool tangents = false;
  for (const Mesh& me : m.meshes)
    for (const Primitive& p : me.primitives) tangents |= p.generated_tangents && p.tangents.size() == p.vertex_count() * 4;
  CHECK(tangents);
  // animation: at 0.5 s the rotors have turned a quarter
  const int rotor = m.find_node("BussardRotor_P");
  CHECK(rotor >= 0);
  std::vector<Mat4> world;
  m.pose(world, 0, 0.5f);
  const Vec3 x = world[std::size_t(rotor)].direction({1, 0, 0});
  CHECK(near(x.x, 0, 1e-3f) && near(x.y, 1, 1e-3f));
  m.pose(world, -1, 0);
  CHECK(near(world[std::size_t(rotor)].direction({1, 0, 0}).x, 1));
  // node-level and material-level groups
  const Material* glass = nullptr;
  for (const Material& mt : m.materials)
    if (mt.name == "Glass") glass = &mt;
  CHECK(glass && glass->alpha == AlphaMode::Blend && glass->double_sided);
  for (const Material& mt : m.materials)
    if (mt.name == "EM_Strobe") CHECK(near(mt.emissive_strength, 10));
  CHECK(m.stats.texture_bytes > 0 && m.stats.triangles > 1000);

  // texture quality: halved on loading
  ModelAsset small;
  opt.max_texture_size = 128;
  CHECK(load_model_memory(glb, "test.glb", small, opt, err));
  for (const Image& im : small.images) CHECK(im.width <= 128 && im.height <= 128);
  opt.max_texture_size = 0;

  // one LOD without LOD nodes, provided tangents
  TestShipOptions plain;
  plain.lods = false;
  plain.animation = false;
  plain.attachments = false;
  ModelAsset p;
  CHECK(load_model_memory(make_test_ship_glb(plain), "plain.glb", p, opt, err));
  CHECK(p.lods.size() == 1 && p.lods[0].root == -1 && p.attachments.empty());
}

static void damaged_tests() {
  ModelAsset m;
  std::string err;
  LoadOptions opt;
  CHECK(!load_model_memory({}, "empty.glb", m, opt, err) && !err.empty());
  std::vector<std::uint8_t> junk(500);
  for (std::size_t i = 0; i < junk.size(); ++i) junk[i] = std::uint8_t(i * 37 + 11);
  CHECK(!load_model_memory(junk, "junk.glb", m, opt, err));
  auto glb = make_test_ship_glb();
  glb.resize(glb.size() / 2);  // cut in half
  CHECK(!load_model_memory(glb, "half.glb", m, opt, err));
  // an index beyond the vertices
  std::vector<std::uint8_t> bin;
  const float pos[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
  const std::uint32_t idx[3] = {0, 1, 7};
  bin.insert(bin.end(), reinterpret_cast<const std::uint8_t*>(pos), reinterpret_cast<const std::uint8_t*>(pos) + 36);
  bin.insert(bin.end(), reinterpret_cast<const std::uint8_t*>(idx), reinterpret_cast<const std::uint8_t*>(idx) + 12);
  const std::string base = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":48}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":12}],
    "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},{"bufferView":1,"componentType":5125,"count":3,"type":"SCALAR"}],
    "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0)";
  CHECK(!load_model_memory(glb_of(base + "}", bin), "badindex.glb", m, opt, err));
  // a required extension the engine lacks
  CHECK(!load_model_memory(glb_of(base + R"(,"extensionsUsed":["KHR_draco_mesh_compression"],"extensionsRequired":["KHR_draco_mesh_compression"]})", bin), "draco.glb", m, opt, err));
  CHECK(err.find("KHR_draco_mesh_compression") != std::string::npos);
  // a good triangle without normals: drawn flat, with a warning
  const std::uint32_t good[3] = {0, 1, 2};
  std::memcpy(bin.data() + 36, good, 12);
  CHECK(load_model_memory(glb_of(base + "}", bin), "flat.glb", m, opt, err));
  CHECK(!m.warnings.empty() && m.meshes[0].primitives[0].generated_normals);
  CHECK(near(m.meshes[0].primitives[0].normals[2], 1));
}

static void config_tests() {
  Json j;
  std::string err;
  CHECK(Json::parse(test_ship_config_json(), j, err));
  ShipConfig s;
  std::vector<std::string> warn;
  CHECK(parse_ship_config(j, "nowhere", s, warn, err));
  CHECK(s.name == "Test-Ship" && s.variants.size() == 2 && s.variants["tactical"].lods.size() == 3);
  CHECK(near(s.variants["tactical"].lods[1].min_screen, 0.06f));
  float col[3];
  CHECK(near(s.emission_level("NavLight_P", 0.1, col), 1));
  CHECK(near(s.emission_level("NavLight_P", 1.5, col), 0));
  CHECK(near(s.emission_level("Strobe", 0.01, col), 1) && near(s.emission_level("Strobe", 0.15, col), 1) && near(s.emission_level("Strobe", 0.1, col), 0) && near(s.emission_level("Strobe", 0.5, col), 0));
  CHECK(near(s.emission_level("Windows", 0, col), 1.2f) && near(col[2], 0.8f));
  CHECK(near(s.emission_level("Deflector", 0, col), 1));  // no control: as the material
  CHECK(name_matches("Nacelle_*", "Nacelle_P") && !name_matches("Nacelle_*", "Bussard_P") && name_matches("*", "x") && name_matches("N?v*_P", "NavLight_P"));
  CHECK(!parse_ship_config(Json::object(), "x", s, warn, err));

  // the folder scan, mapping.json and a broken ship
  namespace fs = std::filesystem;
  const fs::path root = fs::temp_directory_path() / "afu-enhance-test";
  std::error_code ec;
  fs::remove_all(root, ec);
  CHECK(write_test_enhancements(root.string(), err));
  fs::create_directories(root / "Models" / "Broken", ec);
  write_text((root / "Models" / "Broken" / "ship.json").string(), "{\"variants\": ");
  write_text((root / "Models" / "mapping.json").string(), "{\"ENTERPRS.3DV\": \"Test-Ship\"}");
  EnhancementLibrary lib;
  lib.scan(root.string());
  CHECK(lib.ships.size() == 1 && lib.messages.size() >= 1);
  const ShipConfig* e = lib.for_original("enterprs.3dv");
  CHECK(e && e->name == "Test-Ship");
  CHECK(e && !e->variant_path("tactical").empty() && !e->variant_path("cinematic").empty());
  CHECK(!lib.for_original("klingon.3dv"));
  CheckReport rep;
  check_enhancements(root.string(), rep);
  CHECK(rep.errors == 0 && rep.warnings >= 1);  // the broken ship.json is reported by the scan
  if (rep.errors) std::fputs(rep.text().c_str(), stderr);
  CinematicLibrary cl;
  cl.scan(root.string());
  CHECK(cl.for_film("TEST_FLYBY.FVF").size() > 0);
  EnhancementLibrary none;
  none.scan((root / "nothing-here").string());
  CHECK(none.ships.empty() && none.messages.empty());
  fs::remove_all(root, ec);
}

static void cinematic_tests() {
  Json j;
  std::string err;
  CHECK(Json::parse(test_cinematic_json(), j, err));
  CinematicScene sc;
  std::vector<std::string> warn;
  CHECK(parse_cinematic(j, sc, warn, err));
  if (!err.empty()) std::fprintf(stderr, "%s\n", err.c_str());
  CHECK(near(float(sc.duration), 12) && sc.objects.size() == 2 && sc.objects[1].kind == SceneObject::Kind::Planet);
  SceneState st;
  evaluate(sc, 6.0, st);
  CHECK(near(st.objects[0].position.z, 500, 0.01f));  // in_out at the middle: halfway
  evaluate(sc, 4.0, st);
  CHECK(near(st.camera.position.x, 650, 0.01f) && near(st.camera.position.z, 600, 0.01f));  // the spline passes through its keys
  evaluate(sc, 2.0, st);
  CHECK(st.camera.position.z < 900 && st.camera.position.z > 600);
  CHECK(st.look.z == st.objects[0].position.z);  // look_at follows the ship
  evaluate(sc, 11.85, st);
  CHECK(near(st.environment.flash, 1, 1e-3f) && st.environment.warp > 0.5f);
  evaluate(sc, 30.0, st);  // after the end: last keys
  CHECK(near(st.objects[0].position.z, 1400) && near(st.environment.flash, 0));
  std::vector<const SceneEvent*> ev;
  events_between(sc, 11.0, 11.8, ev);
  CHECK(ev.size() == 1 && ev[0]->type == "marker");
  events_between(sc, 11.8, 12.0, ev);
  CHECK(ev.empty());
  CHECK(near(ease(Ease::InOut, 0.5f), 0.5f) && near(ease(Ease::In, 0), 0) && near(ease(Ease::Out, 1), 1));
  // errors
  Json bad;
  CHECK(Json::parse(R"({"duration": 2, "objects": [{"id":"a","model":"x"}], "tracks": [{"target":"b.position","keys":[[0,[0,0,0]]]}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err) && err.find("\"b\"") != std::string::npos);
  CHECK(Json::parse(R"({"duration": 2, "objects": [{"id":"a","model":"x"}], "tracks": [{"target":"a.position","keys":[[1,[0,0,0]],[0,[1,1,1]]]}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 2, "objects": [{"id":"a","model":"x"}], "tracks": [{"target":"a.wobble","keys":[[0,1]]}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  // rotation tracks interpolate as rotations; text tracks step
  CHECK(Json::parse(R"({"duration": 2, "objects": [{"id":"a","model":"x"},{"id":"b","model":"y"}],
    "tracks": [{"target":"a.rotation","keys":[[0,[0,0,0]],[2,[90,0,0]]]}, {"target":"camera.look_at","keys":[[0,"a"],[1,"b"]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  evaluate(sc, 1.0, st);
  const Vec3 f = st.objects[0].rotation.rotate({0, 0, 1});
  CHECK(near(f.x, std::sin(3.14159265f / 4), 1e-3f) && st.camera.look_at == "b");
  evaluate(sc, 0.5, st);
  CHECK(st.camera.look_at == "a");
  // stars that drift past, the warp burst and the shutter
  CHECK(Json::parse(R"({"duration": 4, "environment": {"starfield": {"count": 10, "drift": 500, "depth": 9000, "shutter": 0.05}},
    "objects": [{"id":"burst","flare":{"brightness": 0, "size": 0.05, "vertical": 0.9, "beam": 1}}],
    "tracks": [{"target":"env.star_travel","keys":[[0,[0,0,0]],[4,[0,0,400]]]}, {"target":"burst.brightness","keys":[[1,0],[2,8]]}],
    "events": [{"t": 2, "type": "cut"}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  CHECK(sc.objects.size() == 1 && sc.objects[0].kind == SceneObject::Kind::Flare && near(sc.objects[0].flare.vertical, 0.9f) && sc.objects[0].flare.beam);
  CHECK(sc.environment.drift_count == 500 && near(sc.environment.drift_depth, 9000) && near(sc.environment.shutter, 0.05f));
  evaluate(sc, 1.5, st);
  CHECK(near(st.environment.star_travel.z, 150, 1e-2f) && near(st.objects[0].flare.brightness, 4, 1e-3f));
  CHECK(near(float(shutter_open(sc, 1.5)), 1.45f) && shutter_open(sc, 0.01) == 0);
  CHECK(shutter_open(sc, 2.01) == 2 && near(float(shutter_open(sc, 2.5)), 2.45f));  // no streak across the cut
  // a spline keeps an even speed through unevenly spaced keys
  CHECK(Json::parse(R"({"duration": 6, "objects": [{"id":"a","model":"x"}],
    "tracks": [{"target":"a.position","ease":"spline","keys":[[0,[0,0,0]],[1,[10,0,0]],[1.5,[15,0,0]],[5,[50,0,0]],[6,[60,0,0]]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  for (const double t : {0.5, 1.2, 2.0, 4.0, 5.5}) {
    evaluate(sc, t, st);
    CHECK(near(st.objects[0].position.x, float(t * 10), 1e-2f));
  }
}

// Painted skies and on-screen text in scenes, and the letters.
static void title_tests() {
  Json j;
  std::string err;
  CinematicScene sc;
  std::vector<std::string> warn;
  SceneState st;
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 4, "objects": [
    {"id":"sky","backdrop":{"shader":"galaxy.glsl","sun":[1,0,0]}},
    {"id":"card","opacity":0,"text":{"font":"f.json","colour":[0,0.5,1],"lines":[{"text":"AB","style":"name","size":0.1,"y":0.4},{"glyph":"logo"}]}}],
    "tracks": [{"target":"sky.progress","keys":[[0,0],[4,1]]}, {"target":"card.opacity","keys":[[0,0],[2,1]]}, {"target":"card.scale","keys":[[0,2.5],[4,1]]}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err) && warn.empty());
  CHECK(sc.objects[0].kind == SceneObject::Kind::Backdrop && sc.objects[0].backdrop.sun.x == 1);
  CHECK(sc.objects[1].kind == SceneObject::Kind::Text && sc.objects[1].text.lines.size() == 2 && sc.objects[1].text.lines[1].glyph == "logo");
  evaluate(sc, 1.0, st);
  CHECK(near(st.objects[0].backdrop.progress, 0.25f) && near(st.objects[1].opacity, 0.5f));
  CHECK(near(sc.largest_scale(sc.objects[1]), 2.5f) && near(sc.largest_scale(sc.objects[0]), 1));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"card","text":{"font":"f.json"}}]})", j, err) && !parse_cinematic(j, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"sky","backdrop":{}}]})", j, err) && !parse_cinematic(j, sc, warn, err));

  warn.clear();
  // a camera turned by keys goes evenly through them; two keys at one time are a jump, not a swing
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 5, "tracks": [
    {"target":"camera.rotation","interpolation":"spline","keys":[[0,[0,0,0]],[1,[30,0,0]],[2,[60,0,0]]]},
    {"target":"camera.position","interpolation":"spline","keys":[[0,[0,0,0]],[1,[1,0,0]],[2,[2,0,0]],[2,[100,0,0]],[3,[100,0,0]]]}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err) && warn.empty());
  evaluate(sc, 1.5, st);
  CHECK(st.camera.turned);
  const Vec3 f = st.camera.orientation.rotate({0, 0, 1});
  CHECK(near(std::atan2(std::fabs(f.x), f.z) * 57.29578f, 45, 0.5f) && near(f.y, 0));
  CHECK(near(st.camera.position.x, 1.5f, 0.02f));  // the far side of the jump does not pull at it
  evaluate(sc, 2.5, st);
  CHECK(near(st.camera.position.x, 100));

  // a square A, and a B with a hole; both 1000 high
  Lettering l;
  CHECK(Json::parse(R"({"format":"openafu-lettering","styles":{"name":{"space":100,"tracking":50}},"kerning":{"AB":-50,"A B":-100},"glyphs":{
    "A":{"path":"M0 0L1000 0L1000 -1000L0 -1000Z","right":1000,"advance":1000},
    "B":{"path":"M0 0L1000 0 1000 -1000 0 -1000ZM250 -250L750 -250L750 -750L250 -750Z","right":1000,"advance":1000,"bearing":200}}})", j, err));
  CHECK(parse_lettering(j, l, err));
  SceneTextLine line;
  line.text = "A";
  line.style = "name";
  line.size = 0.1f;
  line.y = 0.5f;
  TextPicture p = draw_text(l, {line}, 100);  // a 10 x 10 square on the middle line, centred
  auto ink = [&] { double s = 0; for (const std::uint8_t c : p.coverage) s += c / 255.0; return s; };
  CHECK(near(float(ink()), 100, 0.01f) && p.left == -7 && p.top == -12 && p.w == 14 && p.h == 14);
  line.text = "B";
  p = draw_text(l, {line}, 100);
  CHECK(near(float(ink()), 75, 0.3f));  // the hole stays open
  line.text = "AB";
  p = draw_text(l, {line}, 100);
  CHECK(p.w == 22 + 4);  // 1000 + 200 + 50 - 50 + 1000
  line.text = "A B";
  p = draw_text(l, {line}, 100);
  CHECK(p.w == 24 + 4);  // 1000 + 200 + 50 + 100 - 100 + 1000
  CHECK(missing_glyph(l, {line}).empty());
  line.text = "A\xC2\xA9";
  CHECK(missing_glyph(l, {line}) == "\xC2\xA9");
  CHECK(Json::parse(R"({"format":"openafu-lettering","glyphs":{"A":{"path":"M0 0Q1 1 2 2Z"}}})", j, err) && !parse_lettering(j, l, err));

  // the title's own letters
  CHECK(read_lettering(std::string(AFU_SOURCE_ENHANCEMENTS) + "/Fonts/tng-title.json", l, err));
  line.text = "\xC2\xAE&\xC2\xA9 1995 Paramount Pictures. All Rights Reserved.";
  SceneTextLine logo;
  logo.glyph = "trek";
  CHECK(missing_glyph(l, {line, logo}).empty());
}

// The scenes that come with OpenAFU.
static void shipped_scene_tests() {
  CinematicLibrary cl;
  cl.scan(AFU_SOURCE_ENHANCEMENTS);
  CHECK(cl.messages.empty());
  const std::pair<const char*, float> films[] = {  // with the films' lengths
      {"WARPOUT1.FVF", 6.27f}, {"WARPOUT2.FVF", 8.6f}, {"WARPOUT3.FVF", 6.07f},
      {"WARPOUT4.FVF", 11.7f}, {"WARPOUT5.FVF", 9.73f}, {"TITLE.FVF", 107.46f}};
  for (const auto& [film, seconds] : films) {
    CinematicScene sc;
    std::vector<std::string> warn;
    std::string err;
    CHECK(read_cinematic(cl.for_film(film), sc, warn, err) && warn.empty());
    CHECK(near(float(sc.duration), seconds) && sc.audio.source == SceneAudio::Source::Film);
    SceneState st;
    evaluate(sc, 0, st);
    CHECK(near(st.environment.fade, 1));  // black at both ends
    evaluate(sc, sc.duration, st);
    CHECK(near(st.environment.fade, 1));
  }
}

static void convention_tests() {
  // glTF +X (port) is the game's -x (x is starboard there); up is -y in the game; forward stays +z.
  const Vec3 g = gltf_to_game({1, 2, 3});
  CHECK(g.x == -1 && g.y == -2 && g.z == 3);
  const Vec3 b = game_to_gltf(g);
  CHECK(b.x == 1 && b.y == 2 && b.z == 3);
  // a proper rotation (no mirror): the cross product keeps its sense
  const Vec3 cx = cross(gltf_to_game({1, 0, 0}), gltf_to_game({0, 1, 0}));
  CHECK(cx.z == 1);
}

int main() {
  json_tests();
  model_tests();
  damaged_tests();
  config_tests();
  cinematic_tests();
  title_tests();
  shipped_scene_tests();
  convention_tests();
  std::printf("enhance tests: %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
