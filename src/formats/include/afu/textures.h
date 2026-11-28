// 3D texture images (.img = GIF, .lbm = IFF PBM), materials (.mtl/.mtr/.dmg) and models (.3dv/.3dr/.pc1-6).
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace afu {

struct TextureImage {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint8_t> pixels;                // palette indices
  std::vector<std::array<std::uint8_t, 3>> palette;  // 8-bit RGB as stored in the file
};

// Single-frame GIF (first image of the file; interlace and local palettes handled).
std::optional<TextureImage> parse_gif(std::span<const std::uint8_t> file);
// IFF "FORM PBM " with BMHD/CMAP/BODY (RLE when BMHD compression == 1); other chunks are skipped.
std::optional<TextureImage> parse_lbm(std::span<const std::uint8_t> file);

struct MaterialEntry {
  std::uint32_t type = 0;
  std::string image_file;  // e.g. "STATW.IMG"
  std::string object_name;
};
struct MaterialFile {
  std::vector<MaterialEntry> entries;
};
std::optional<MaterialFile> parse_material(std::span<const std::uint8_t> file);

struct Face {
  std::uint16_t material = 0;
  bool flag = false;
  std::array<std::uint16_t, 3> v{};
};
struct Mesh {
  bool vertices_flag = false;
  std::vector<std::array<float, 3>> vertices;
  std::vector<std::array<std::uint32_t, 2>> uvs;  // raw as stored
  std::vector<Face> faces;
  std::vector<std::array<float, 3>> vertex_normals, face_normals;
  std::vector<float> face_distances;
};
struct Model {
  std::string name;
  std::array<float, 3> size{}, centre{};
  std::vector<Mesh> meshes;
};
std::optional<Model> parse_model(std::span<const std::uint8_t> file);

}  // namespace afu
