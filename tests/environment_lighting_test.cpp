#include <merlin/render/diffuse_environment.hpp>

#include <merlin/render/backend.hpp>
#include <merlin/render/specular_environment.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {

bool Finite(const merlin::Vec3& value) {
  return std::isfinite(value.x) && std::isfinite(value.y) &&
         std::isfinite(value.z);
}

float Difference(const merlin::Vec3& lhs, const merlin::Vec3& rhs) {
  return std::abs(lhs.x - rhs.x) + std::abs(lhs.y - rhs.y) +
         std::abs(lhs.z - rhs.z);
}

// A 64x32 RLE Radiance image whose every texel is exactly 1.0: the RGBE
// bytes (128, 128, 128, 129) decode to 128 * 2^(129 - 136) = 1.
void WriteUniformEnvironment(const std::filesystem::path& path) {
  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  assert(stream);
  stream << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 32 +X 64\n";
  for (int row = 0; row < 32; ++row) {
    const std::array<unsigned char, 4> marker{2, 2, 0, 64};
    stream.write(reinterpret_cast<const char*>(marker.data()),
        static_cast<std::streamsize>(marker.size()));
    for (int channel = 0; channel < 4; ++channel) {
      const std::array<unsigned char, 2> run{
          128 + 64, static_cast<unsigned char>(channel == 3 ? 129 : 128)};
      stream.write(reinterpret_cast<const char*>(run.data()),
          static_cast<std::streamsize>(run.size()));
    }
  }
  assert(stream);
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "usage: environment_lighting_test ENVIRONMENT_HDR\n";
    return 1;
  }
  const auto environment =
      merlin::render::LoadDiffuseEnvironment(argv[1]);
  assert(environment.width == 1024);
  assert(environment.height == 512);
  const auto packaged = merlin::render::PackagedDiffuseEnvironment();
  assert(packaged.width == environment.width && packaged.height == environment.height);
  for (std::size_t i = 0; i < environment.coefficients.size(); ++i) {
    const auto& a = environment.coefficients[i];
    const auto& b = packaged.coefficients[i];
    assert(std::abs(a.x - b.x) < 1.0e-6F);
    assert(std::abs(a.y - b.y) < 1.0e-6F);
    assert(std::abs(a.z - b.z) < 1.0e-6F);
    assert(a.w == b.w);
  }
  for (const auto& coefficient : environment.coefficients) {
    assert(std::isfinite(coefficient.x));
    assert(std::isfinite(coefficient.y));
    assert(std::isfinite(coefficient.z));
  }
  assert(environment.coefficients[0].x > 0.0F);
  assert(environment.coefficients[0].y > 0.0F);
  assert(environment.coefficients[0].z > 0.0F);

  const auto up = merlin::render::EvaluateDiffuseEnvironment(
      environment, {0.0F, 1.0F, 0.0F});
  const auto horizon = merlin::render::EvaluateDiffuseEnvironment(
      environment, {1.0F, 0.0F, 0.0F});
  const auto down = merlin::render::EvaluateDiffuseEnvironment(
      environment, {0.0F, -1.0F, 0.0F});
  assert(Finite(up));
  assert(Finite(horizon));
  assert(Finite(down));
  assert(std::max({Difference(up, horizon), Difference(up, down),
             Difference(horizon, down)}) > 0.01F);

  // A uniform radiance-1 environment must evaluate to irradiance/pi of 1 in
  // every direction; this pins the SH basis and Lambert convolution factors.
  const auto uniform_path = std::filesystem::temp_directory_path() /
                            "merlin-uniform-environment.hdr";
  WriteUniformEnvironment(uniform_path);
  std::vector<std::uint8_t> pixels;
  const auto uniform =
      merlin::render::LoadDiffuseEnvironment(uniform_path, &pixels);
  const auto projected = merlin::render::ProjectDiffuseEnvironment(
      uniform.width, uniform.height, pixels);
  for (std::size_t i = 0; i < uniform.coefficients.size(); ++i) {
    const auto& a = projected.coefficients[i];
    const auto& b = uniform.coefficients[i];
    assert(a.x == b.x && a.y == b.y && a.z == b.z);
  }
  const auto rgbe = merlin::render::EncodeEnvironmentRgbe({8.0F, 0.5F, 2.0F});
  const std::array<std::uint8_t, 4> expected_rgbe{128, 8, 32, 132};
  assert(rgbe == expected_rgbe);
  const auto hdr = merlin::render::EvaluateDiffuseEnvironment(
      merlin::render::ProjectDiffuseEnvironment(1, 1, rgbe), {0, 1, 0});
  assert(Difference(hdr, {8.0F, 0.5F, 2.0F}) < 2.0e-6F);
  for (const auto& normal :
      {merlin::Vec3{0.0F, 1.0F, 0.0F}, merlin::Vec3{1.0F, 0.0F, 0.0F},
          merlin::Vec3{0.0F, 0.0F, -1.0F},
          merlin::Vec3{0.577F, -0.577F, 0.577F}}) {
    const auto value =
        merlin::render::EvaluateDiffuseEnvironment(uniform, normal);
    assert(std::abs(value.x - 1.0F) < 0.01F);
    assert(std::abs(value.y - 1.0F) < 0.01F);
    assert(std::abs(value.z - 1.0F) < 0.01F);
    const auto analytic = merlin::render::EvaluateDiffuseEnvironment(
        merlin::render::UniformDiffuseEnvironment(), normal);
    assert(Difference(analytic, {1, 1, 1}) < 1.0e-6F);
  }
  std::filesystem::remove(uniform_path);

  const auto atlas = merlin::render::BuildSpecularEnvironment(uniform.width, uniform.height, pixels);
  const std::array<std::uint8_t, 4> white{128, 128, 128, 129};
  const auto constant_atlas = merlin::render::BuildSpecularEnvironment(1, 1, white);
  assert(constant_atlas.pixels == atlas.pixels);
  assert(atlas.width == merlin::render::kSpecularEnvironmentWidth);
  assert(atlas.height == merlin::render::kSpecularEnvironmentHeight);
  for (const auto row : {0U, 256U, 384U, 448U, 480U, 512U, 543U}) {
    const auto index = row * atlas.width * 4;
    assert(std::equal(atlas.pixels.begin() + index, atlas.pixels.begin() + index + 4,
        pixels.begin()));
  }
  const auto integrated_fresnel = [&](std::uint32_t roughness_row) {
    const auto index = ((448U + roughness_row) * atlas.width + 127U) * 4;
    return (256U * atlas.pixels[index] + atlas.pixels[index + 1] +
            256U * atlas.pixels[index + 2] + atlas.pixels[index + 3]) / 65535.0;
  };
  assert(std::abs(integrated_fresnel(0) - 1.0) < 0.01);
  assert(std::abs(integrated_fresnel(63) - (1.0 - std::log(2.0))) < 0.01);

  bool missing_rejected{};
  try {
    (void)merlin::render::LoadDiffuseEnvironment(
        std::filesystem::path(argv[1]).parent_path() / "missing.hdr");
  } catch (const merlin::render::RendererError& error) {
    missing_rejected =
        error.code() == merlin::render::RendererErrorCode::InvalidRequest &&
        error.operation() == "load environment HDR";
  }
  assert(missing_rejected);
}
