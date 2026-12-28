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
  CHECK(Json::parse(R"({"duration": 4, "environment": {"starfield": {"count": 10, "drift": 500, "depth": 9000, "distant": 0.8, "shutter": 0.05}},
    "objects": [{"id":"burst","flare":{"brightness": 0, "size": 0.05, "vertical": 0.9, "beam": 1}}],
    "tracks": [{"target":"env.star_travel","keys":[[0,[0,0,0]],[4,[0,0,400]]]}, {"target":"burst.brightness","keys":[[1,0],[2,8]]}],
    "events": [{"t": 2, "type": "cut"}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  CHECK(sc.objects.size() == 1 && sc.objects[0].kind == SceneObject::Kind::Flare && near(sc.objects[0].flare.vertical, 0.9f) && sc.objects[0].flare.beam);
  CHECK(sc.environment.drift_count == 500 && near(sc.environment.drift_depth, 9000) && near(sc.environment.drift_distant, 0.8f) && near(sc.environment.shutter, 0.05f));
  evaluate(sc, 1.5, st);
  CHECK(near(st.environment.star_travel.z, 150, 1e-2f) && near(st.objects[0].flare.brightness, 4, 1e-3f));
  CHECK(near(float(shutter_open(sc, 1.5)), 1.45f) && shutter_open(sc, 0.01) == 0);
  CHECK(shutter_open(sc, 2.01) == 2 && near(float(shutter_open(sc, 2.5)), 2.45f));  // no streak across the cut
  CHECK(near(float(shutter_open(sc, 1.5, -1, 0.25)), 1.25f));
  {
    CinematicScene per;
    CHECK(Json::parse(R"({"duration": 4, "tracks": [{"target": "env.shutter", "keys": [[0, 0.1], [2, 0.3]]}, {"target": "env.star_distant", "keys": [[0, 0.5]]}]})", bad, err) && parse_cinematic(bad, per, warn, err));
    evaluate(per, 1, st);
    CHECK(near(st.environment.shutter, 0.2f) && near(st.environment.drift_distant, 0.5f));
  }
  // beams between two moving objects, and explosions
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"a","model":"x"},{"id":"b","model":"y","position":[0,0,100]},
    {"id":"tow","beam":{"from":"a","from_offset":[0,2,0],"to":"b","colour":[0,0,1],"width":9,"style":"tractor"}},
    {"id":"blast","burst":{"start":1.5,"radius":20,"life":3,"puffs":40,"sparks":200,"seed":7}}],
    "tracks": [{"target":"a.position","keys":[[0,[0,0,0]],[4,[40,0,0]]]}, {"target":"tow.reach","keys":[[0,0],[2,1]]},
               {"target":"tow.brightness","keys":[[0,1],[4,3]]}, {"target":"blast.brightness","keys":[[0,1],[4,2]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  CHECK(sc.objects.size() == 4 && sc.objects[2].kind == SceneObject::Kind::Beam && sc.objects[2].beam.tractor && near(sc.objects[2].beam.width, 9));
  CHECK(sc.objects[3].kind == SceneObject::Kind::Burst && sc.objects[3].burst.sparks == 200 && near(sc.objects[3].burst.start, 1.5f));
  evaluate(sc, 1.0, st);
  CHECK(near(st.objects[2].beam.reach, 0.5f) && near(st.objects[2].beam.brightness, 1.5f) && near(st.objects[3].burst.brightness, 1.25f));
  const Vec3 tow_from = st.place("a", {0, 2, 0});
  CHECK(near(tow_from.x, 10, 1e-3f) && near(tow_from.y, 2, 1e-3f) && near(st.place("b", {}).z, 100, 1e-3f));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"tow","beam":{"from":"nobody"}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  // engines flaring up, fixed to a ship; and to one that is not there
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"ship","model":"x"},
    {"id":"glow","position":[125,0,-75],"flare":{"glow": 1, "on": "ship", "to": [0,0,-205], "vertical": 1}}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  CHECK(sc.objects[1].flare.glow && sc.objects[1].flare.on == "ship" && near(sc.objects[1].flare.to.z, -205));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"glow","flare":{"glow": 1, "on": "ship"}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  // a beam that shoots out from one ship to another; one without an end, and one to a ship that is not there
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"a","model":"x"}, {"id":"b","model":"y"},
    {"id":"beam","position":[1,2,3],"ray":{"on":"a","to":[4,5,6],"to_on":"b","colour":[1,0.1,0],"width":5,"end":0}}],
    "tracks": [{"target":"beam.end","keys":[[1,0],[2,1]]}, {"target":"beam.brightness","keys":[[1,2],[2,4]]}, {"target":"beam.to","keys":[[1,[4,5,6]],[2,[4,5,8]]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  CHECK(sc.objects[2].kind == SceneObject::Kind::Ray && sc.objects[2].ray.on == "a" && sc.objects[2].ray.to_on == "b" && near(sc.objects[2].ray.width, 5));
  evaluate(sc, 1.5, st);
  CHECK(near(st.objects[2].ray.end, 0.5f) && near(st.objects[2].ray.brightness, 3) && near(st.objects[2].ray.to.z, 7));
  // one along a bent way with soft ends, and one with a broken way
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"beam","ray":{"to":[9,0,9],"path":[[0,0,5],[4,0,9]],"soft_start":3,"soft_end":6}}],
    "tracks": [{"target":"beam.soft_end","keys":[[1,6],[2,0]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  evaluate(sc, 1.5, st);
  CHECK(sc.objects[0].ray.path.size() == 2 && near(sc.objects[0].ray.path[1].x, 4) && near(st.objects[0].ray.soft_start, 3) && near(st.objects[0].ray.soft_end, 3));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"beam","ray":{"to":[9,0,9],"path":[[0,5]]}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"beam","ray":{"width":5}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"beam","ray":{"to":[0,0,9],"on":"ship"}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  // a fireball on a ship that grows; one without a size, and one on a ship that is not there
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"ship","model":"x"},
    {"id":"blaze","position":[0,-7,0],"fireball":{"on":"ship","core":40,"size":200,"brightness":2,"rough":0.3}}],
    "tracks": [{"target":"blaze.core","keys":[[1,40],[2,60]]}, {"target":"blaze.size","keys":[[1,200],[2,300]]}, {"target":"blaze.brightness","keys":[[1,2],[2,4]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  evaluate(sc, 1.5, st);
  CHECK(sc.objects[1].kind == SceneObject::Kind::Fireball && sc.objects[1].fireball.on == "ship" && near(sc.objects[1].fireball.rough, 0.3f));
  CHECK(near(st.objects[1].fireball.core, 50) && near(st.objects[1].fireball.size, 250) && near(st.objects[1].fireball.brightness, 3));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"blaze","fireball":{"core":40}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"blaze","fireball":{"size":40,"on":"ship"}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  // solid letters, and a sky that turns
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"logo","text":{"font":"f.json","lines":[{"text":"A"}],
    "sides":{"depth":0.5,"colour":[0,0.5,1],"vanish":[0.1,0.9]}}}],
    "tracks": [{"target":"logo.depth","keys":[[0,0],[2,1]]}, {"target":"env.star_turn","ease":"step","keys":[[0,[0,0,0,1]],[1,[0,1,0,0]]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  CHECK(near(sc.objects[0].text.depth, 0.5f) && near(sc.objects[0].text.vanish[1], 0.9f) && near(sc.objects[0].text.side[2], 1));
  evaluate(sc, 1.5, st);
  CHECK(near(st.objects[0].text.depth, 0.75f) && near(st.environment.star_turn.y, 1));
  // fires and lights that ride on an object
  CHECK(Json::parse(R"({"duration": 4, "lights": [{"id":"glow","type":"point","on":"base","position":[0,5,0],"intensity":10}],
    "objects": [{"id":"base","model":"x","position":[100,0,0]},
    {"id":"flame","position":[0,8,0],"fire":{"on":"base","direction":[0,0,0],"length":30,"width":6,"colour":[0.5,0,1]}},
    {"id":"torn","sparks":{"on":"base","sources":[[1,2,3,0,0,2,50],[4,5,6]],"count":99999,"every":0}}],
    "tracks": [{"target":"flame.brightness","keys":[[0,1],[4,3]]}]})", bad, err));
  CHECK(parse_cinematic(bad, sc, warn, err));
  CHECK(sc.objects[1].kind == SceneObject::Kind::Fire && sc.objects[1].fire.on == "base" && !sc.objects[1].fire.ball && sc.lights[0].on == "base");
  CHECK(near(sc.objects[1].fire.direction.y, 1) && near(sc.objects[1].fire.length, 30) && near(sc.objects[1].fire.colour[2], 1));
  CHECK(sc.objects[2].kind == SceneObject::Kind::Sparks && sc.objects[2].sparks.sources.size() == 2 && sc.objects[2].sparks.count == 1000 && sc.objects[2].sparks.every > 0);
  CHECK(near(sc.objects[2].sparks.sources[0].direction.z, 1) && near(sc.objects[2].sparks.sources[0].reach, 50) && near(sc.objects[2].sparks.sources[1].direction.y, 1));
  evaluate(sc, 2.0, st);
  CHECK(near(st.objects[1].fire.brightness, 2) && near(st.place("base", {0, 8, 0}).x, 100) && near(st.place("base", {0, 8, 0}).y, 8));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"flame","fire":{"on":"nobody"}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 4, "objects": [{"id":"torn","sparks":{"on":"nobody"}}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 4, "lights": [{"id":"glow","type":"point","on":"nobody"}], "objects": [{"id":"base","model":"x"}]})", bad, err));
  CHECK(!parse_cinematic(bad, sc, warn, err));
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
static void planet_tests() {
  Json j;
  std::string err;
  CinematicScene sc;
  std::vector<std::string> warn;
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 4, "objects": [
    {"id":"plain","planet":{"radius":10}},
    {"id":"moon","rotation":[90,0,0],"planet":{"radius":5,"surface":"moon.glsl","size":99999,"seed":2,"features":0,"sun":[0,0,-1],
      "relief":0.5,"detail":0.25,"atmosphere_density":0.01,"haze":0.2,"cloud_colour":[0.1,0.2,0.3]}},
    {"id":"tinted","planet":{"surface":"moon.glsl","colour":[0.5,0.25,1],"close":{"at":[0,0,2],"spread":200}}}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err) && warn.empty());
  const ScenePlanet &plain = sc.objects[0].planet, &moon = sc.objects[1].planet;
  CHECK(plain.surface.empty() && near(plain.colour[0], 0.4f) && plain.features == 1 && length(plain.sun) == 0);
  CHECK(moon.surface == "moon.glsl" && moon.size == 4096 && near(moon.features, 0.1f) && moon.sun.z == -1 && length(moon.seed) > 0);
  CHECK(moon.colour[0] == 1 && moon.colour[2] == 1 && near(sc.objects[2].planet.colour[1], 0.25f));  // painted: not tinted unless asked
  CHECK(plain.close.empty() && sc.objects[2].planet.close.size() == 1 && sc.objects[2].planet.close[0].at.z == 2 && sc.objects[2].planet.close[0].spread == 60 &&
        sc.objects[2].planet.close[0].size == 4096);
  {  // several finely painted parts, lights and a ring; a planet behind mist
    CinematicScene many;
    CHECK(Json::parse(R"({"format":"openafu-cinematic","version":1,"duration":4,"objects":[{"id":"device","opacity":0.5,"planet":{"radius":10,
      "close":[{"at":[0,1,0],"spread":5},{"at":[0,1,0],"spread":0.5,"size":1024},{"spread":3}],"lights":{"brightness":2,"range":0.00002,"colour":[1,0.2,0]},
      "ring":{"radius":4,"width":0.5,"axis":[0,0,1],"bands":[{"at":0,"colour":[0,0,1]},{"at":1,"colour":[0,1,0],"cover":0.5}]}}}],
      "tracks":[{"target":"device.opacity","keys":[[0,0.5],[4,1]]}]})", j, err));
    CHECK(parse_cinematic(j, many, warn, err));
    const ScenePlanet& d = many.objects[0].planet;
    CHECK(d.close.size() == 2 && d.close[1].size == 1024 && near(d.close[1].spread, 0.5f));  // (a part without a direction is left out)
    CHECK(d.lights == 2 && near(d.light_hot[1], 0.2f) && d.ring.size() == 2 && d.ring_radius == 4 && d.ring_axis.z == 1 && near(d.ring[1].cover, 0.5f));
    SceneState half;
    evaluate(many, 2, half);
    CHECK(near(half.objects[0].opacity, 0.75f));
  }
  CHECK(near(moon.relief, 0.5f) && near(moon.detail, 0.25f) && near(moon.atmosphere_density, 0.01f) && near(moon.haze, 0.2f) && near(moon.cloud[2], 0.3f));
  SceneState st;
  evaluate(sc, 1, st);
  CHECK(std::fabs(st.objects[1].rotation.y) > 0.5f);  // planets turn as other objects do
}

// Two shots, the second dissolving in over the first.
static void shot_tests() {
  Json j;
  std::string err;
  std::vector<std::string> warn;
  CinematicScene sc;
  SceneState st;
  CHECK(Json::parse(R"({"duration": 6, "shots": [{"id": "far"}, {"id": "near", "from": 2, "dissolve": 1}], "objects": [{"id":"a","model":"x"}],
    "environment": {"starfield": {"shutter": 0.05}}, "tracks": [
    {"target":"camera.position","shot":"far","keys":[[0,[0,0,0]],[4,[4,0,0]]]},
    {"target":"camera.position","shot":"near","keys":[[2,[100,0,0]],[4,[120,0,0]]]},
    {"target":"env.fade","keys":[[0,1],[4,0]]}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err));
  CHECK(sc.shot_at(1.9) == 0 && sc.shot_at(2.0) == 1 && sc.shot_at(6) == 1);
  CHECK(near(sc.shot_share(1, 2.5), 0.5f) && sc.shot_share(1, 3.5) == 1 && sc.shot_share(0, 1) == 1);
  evaluate(sc, 1.0, st);
  CHECK(near(st.eye.x, 1) && near(st.environment.fade, 0.75f));
  evaluate(sc, 2.5, st);
  CHECK(near(st.eye.x, 105));
  evaluate(sc, 2.5, st, 0);  // the first goes on meanwhile
  CHECK(near(st.eye.x, 2.5f) && near(st.environment.fade, 0.375f));
  CHECK(near(float(shutter_open(sc, 2.01)), 2.0f) && near(float(shutter_open(sc, 2.01, 0)), 1.96f));
  CHECK(Json::parse(R"({"duration": 2, "shots": [{"id": "far"}], "tracks": [{"target":"env.fade","shot":"nowhere","keys":[[0,1]]}]})", j, err));
  CHECK(!parse_cinematic(j, sc, warn, err) && err.find("nowhere") != std::string::npos);
  CHECK(Json::parse(R"({"duration": 5, "shots": [{"id": "a"}, {"id": "b", "from": 1, "dissolve": 2}, {"id": "c", "from": 2}]})", j, err));
  CHECK(!parse_cinematic(j, sc, warn, err));
}

// Shots that show the original film, between shots drawn anew.
static void film_shot_tests() {
  Json j;
  std::string err;
  std::vector<std::string> warn;
  CinematicScene sc;
  const double spp = 0.066666;  // as the films' heads say: a little less than a fifteenth
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 12, "aspect": "8:5",
    "shots": [{"id": "fly"}, {"id": "crew", "from": 2.0, "film": true}, {"id": "scout", "from": 4.0, "dissolve": 1}, {"id": "end", "from": 9.0, "film": true}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err) && warn.empty());
  CHECK(sc.shows_film() && !sc.shots[0].film && sc.shots[1].film);
  CHECK(sc.film_picture(2.0, 1, spp) == 30 && sc.film_picture(3.0, 1, spp) == 45);
  // the first and last picture at the cuts, whatever the clock's rounding
  CHECK(sc.film_picture(1.99, 1, spp) == 30 && sc.film_picture(1.99999, 0, spp) == 29);
  CHECK(sc.film_picture(4.9999, 1, spp) == 74 && sc.film_picture(5.2, 1, spp) == 74);  // (it goes on under the dissolve)
  CHECK(sc.film_picture(8.99999, -1, spp) == 134 && sc.film_picture(9.0, -1, spp) == 135);
  int last = -1;  // the film never has to go back while the scene plays
  for (double t = 0; t < 12; t += 0.001) {
    const int k = sc.film_picture(t, sc.shot_share(sc.shot_at(t), t) < 1 ? sc.shot_at(t) - 1 : -1, spp);
    CHECK(k >= last && k <= last + 1);
    last = k;
  }
  CHECK(Json::parse(R"({"duration": 5, "shots": [{"id": "a", "film": true}, {"id": "b", "from": 1, "film": true, "dissolve": 1}]})", j, err));
  CHECK(!parse_cinematic(j, sc, warn, err));
  CHECK(Json::parse(R"({"duration": 5, "shots": [{"id": "a"}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err) && !sc.shows_film());

  // a ship that decloaks, and one that casts no shadow
  warn.clear();
  SceneState st;
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 4, "objects": [{"id":"bird","model":"Garidian-Warbird"}, {"id":"scout","model":"Garidian-Scout","shadows":false}],
    "tracks": [{"target":"bird.opacity","keys":[[1,0],[3,1]]}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err) && warn.empty());
  CHECK(sc.objects[0].shadows && !sc.objects[1].shadows);
  evaluate(sc, 0, st);
  CHECK(st.objects[0].opacity == 0 && st.objects[1].opacity == 1);
  evaluate(sc, 2, st);
  CHECK(near(st.objects[0].opacity, 0.5f));
  evaluate(sc, 4, st);
  CHECK(st.objects[0].opacity == 1);

  // waves over a model's picture
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 4, "objects": [{"id":"bird","model":"Garidian-Warbird","ripple":{"length":120,"period":2}}, {"id":"scout","model":"Garidian-Scout"}],
    "tracks": [{"target":"bird.ripple","keys":[[0,0],[2,6],[4,0]]}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err) && warn.empty());
  evaluate(sc, 1, st);
  CHECK(near(st.objects[0].ripple.size, 3) && st.objects[0].ripple.length == 120 && st.objects[0].ripple.period == 2 && st.objects[1].ripple.size == 0);
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 4, "objects": [{"id":"bird","model":"Garidian-Warbird","ripple":{"length":0}}]})", j, err) && !parse_cinematic(j, sc, warn, err));

  // a figure that is beamed out
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 9, "objects": [{"id":"man","model":"Dome-Figure","transport":{"start":2,"duration":3.7,"height":1.2}}, {"id":"other","model":"Dome-Figure"}]})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err));
  CHECK(sc.objects[0].transport.start == 2 && near(sc.objects[0].transport.duration, 3.7f) && sc.objects[0].transport.linger == 1 && near(sc.objects[0].transport.height, 1.2f));
  CHECK(sc.objects[1].transport.start < 0);
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 9, "objects": [{"id":"man","model":"Dome-Figure","transport":{"duration":1.5}}]})", j, err) && !parse_cinematic(j, sc, warn, err));
}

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

  // a picture narrower than the shots are made for keeps their full width; a wider one keeps the height
  CHECK(Json::parse(R"({"format": "openafu-cinematic", "duration": 1, "camera": {"fov": 30, "frame": 1.6}})", j, err));
  CHECK(parse_cinematic(j, sc, warn, err));
  evaluate(sc, 0, st);
  CHECK(near(framed_fov(st, 1.6f), 30) && near(framed_fov(st, 2.4f), 30));
  CHECK(near(std::tan(framed_fov(st, 0.8f) / 2 / 57.29578f), 2 * std::tan(15 / 57.29578f), 0.001f));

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
      {"WARPOUT4.FVF", 11.7f}, {"WARPOUT5.FVF", 9.73f}, {"TITLE.FVF", 107.46f},
      {"ADMARRIV.FVF", 23.6667f}, {"ZOOARRIV.FVF", 32.4667f}, {"HO3ARRIV.FVF", 22.0f}, {"5THARRIV.FVF", 17.3333f}};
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

// The bridge viewer's stars: the ship's speed is eased into, and the same at any frame rate.
static void star_travel_tests() {
  StarTravel fine, coarse;
  fine.speed = coarse.speed = 2;
  float before = 2;
  for (int i = 0; i < 1200; ++i) {
    fine.step(9, 1 / 240.0);
    CHECK(fine.speed >= before - 1e-4f && fine.speed <= 9.001f && fine.speed - before < 0.05f);  // no jump, no overshoot
    before = fine.speed;
  }
  for (int i = 0; i < 100; ++i) coarse.step(9, 1 / 20.0);
  CHECK(std::fabs(fine.speed - 9) < 0.01f && std::fabs(fine.speed - coarse.speed) < 0.01f);
  CHECK(std::fabs(fine.distance - coarse.distance) < 0.2);
  const double gone = fine.distance;
  fine.step(9, 0);
  CHECK(fine.distance == gone);
  for (int i = 0; i < 2400; ++i) fine.step(0, 1 / 240.0);
  CHECK(fine.speed >= 0 && fine.speed < 0.01f);  // and to rest

  CinematicLibrary cl;
  cl.scan(AFU_SOURCE_ENHANCEMENTS);
  for (const char* picture : {"vwklingn.spr", "VWREBROK.SPR", "vwrelay.spr", "vwstfern.spr", "vwwonk.spr", "vwsthole.spr"})
    CHECK(cl.only_sky(picture));
  for (const char* picture : {"vwspace.spr", "vwwarped.spr", "viewpent.spr", "vwstunit.spr"}) CHECK(!cl.only_sky(picture));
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
  planet_tests();
  shot_tests();
  film_shot_tests();
  title_tests();
  shipped_scene_tests();
  star_travel_tests();
  convention_tests();
  std::printf("enhance tests: %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
