#include <merlin/render/diffuse_environment.hpp>

#include <merlin/render/backend.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace merlin::render {

namespace {

constexpr double kPi = 3.14159265358979323846;

[[noreturn]] void Fail(const std::filesystem::path& path,
    const std::string& detail) {
  throw RendererError(RendererErrorCode::InvalidRequest,
      "load environment HDR", path.string() + ": " + detail);
}

std::uint8_t ReadByte(std::istream& stream,
    const std::filesystem::path& path) {
  char value{};
  if (!stream.get(value)) {
    Fail(path, "unexpected end of file");
  }
  return static_cast<std::uint8_t>(static_cast<unsigned char>(value));
}

void ReadBytes(std::istream& stream, std::uint8_t* destination,
    std::size_t count, const std::filesystem::path& path) {
  stream.read(reinterpret_cast<char*>(destination),
      static_cast<std::streamsize>(count));
  if (stream.gcount() != static_cast<std::streamsize>(count)) {
    Fail(path, "unexpected end of scanline");
  }
}

std::array<double, 9> ShBasis(double x, double y, double z) {
  return {
      0.28209479177387814,
      0.4886025119029199 * y,
      0.4886025119029199 * z,
      0.4886025119029199 * x,
      1.0925484305920792 * x * y,
      1.0925484305920792 * y * z,
      0.31539156525252005 * (3.0 * z * z - 1.0),
      1.0925484305920792 * x * z,
      0.5462742152960396 * (x * x - y * y),
  };
}

Vec3 DecodeRgbe(const std::uint8_t* rgbe) {
  if (rgbe[3] == 0) {
    return {};
  }
  const auto scale = std::ldexp(1.0F, static_cast<int>(rgbe[3]) - 136);
  return {static_cast<float>(rgbe[0]) * scale,
      static_cast<float>(rgbe[1]) * scale,
      static_cast<float>(rgbe[2]) * scale};
}

class DiffuseProjection {
public:
  DiffuseProjection(std::uint32_t width, std::uint32_t height)
      : width_(width), height_(height), delta_theta_(kPi / height),
        delta_phi_(2.0 * kPi / width) {}

  template <typename ReadRadiance>
  void AddRow(std::uint32_t row, ReadRadiance read_radiance) {
    const auto theta = kPi * (static_cast<double>(row) + 0.5) / height_;
    const auto sin_theta = std::sin(theta);
    const auto y = std::cos(theta);
    const auto solid_angle = sin_theta * delta_theta_ * delta_phi_;
    for (std::uint32_t column = 0; column < width_; ++column) {
      const auto phi = 2.0 * kPi * (static_cast<double>(column) + 0.5) / width_;
      const auto basis = ShBasis(sin_theta * std::cos(phi), y, sin_theta * std::sin(phi));
      const auto radiance = read_radiance(column);
      for (std::size_t coefficient = 0; coefficient < basis.size(); ++coefficient) {
        const auto weight = basis[coefficient] * solid_angle;
        coefficients_[coefficient][0] += radiance.x * weight;
        coefficients_[coefficient][1] += radiance.y * weight;
        coefficients_[coefficient][2] += radiance.z * weight;
      }
    }
  }

  DiffuseEnvironment Finish() const {
    // The clamped-cosine kernel divided by pi scales bands 0, 1 and 2
    // by 1, 2/3 and 1/4 respectively.
    constexpr std::array<double, 9> lambert{1.0, 2.0 / 3.0, 2.0 / 3.0,
        2.0 / 3.0, 0.25, 0.25, 0.25, 0.25, 0.25};
    DiffuseEnvironment result{width_, height_};
    for (std::size_t i = 0; i < coefficients_.size(); ++i) {
      result.coefficients[i] = {static_cast<float>(coefficients_[i][0] * lambert[i]),
          static_cast<float>(coefficients_[i][1] * lambert[i]),
          static_cast<float>(coefficients_[i][2] * lambert[i]), 0.0F};
    }
    return result;
  }

private:
  std::uint32_t width_;
  std::uint32_t height_;
  double delta_theta_;
  double delta_phi_;
  std::array<std::array<double, 3>, 9> coefficients_{};
};

} // namespace

DiffuseEnvironment LoadDiffuseEnvironment(const std::filesystem::path& path) {
  return LoadDiffuseEnvironment(path, nullptr);
}

DiffuseEnvironment LoadDiffuseEnvironment(
    const std::filesystem::path& path, std::vector<std::uint8_t>* rgbe_pixels) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    Fail(path, "file could not be opened");
  }

  std::string line;
  if (!std::getline(stream, line) || line != "#?RADIANCE") {
    Fail(path, "missing Radiance signature");
  }
  bool rgbe_format{};
  while (std::getline(stream, line) && !line.empty()) {
    rgbe_format = rgbe_format || line == "FORMAT=32-bit_rle_rgbe";
  }
  if (!rgbe_format) {
    Fail(path, "FORMAT=32-bit_rle_rgbe is required");
  }
  if (!std::getline(stream, line)) {
    Fail(path, "missing resolution");
  }
  std::istringstream resolution(line);
  std::string y_orientation;
  std::string x_orientation;
  DiffuseEnvironment result;
  if (!(resolution >> y_orientation >> result.height >> x_orientation >>
          result.width) ||
      y_orientation != "-Y" || x_orientation != "+X" ||
      result.width < 8 || result.width > 32767 || result.height == 0) {
    Fail(path, "only -Y height +X width Radiance images are supported");
  }

  DiffuseProjection projection(result.width, result.height);
  std::vector<std::uint8_t> pixels;
  std::vector<std::uint8_t> scanline(
      static_cast<std::size_t>(result.width) * 4U);
  for (std::uint32_t row = 0; row < result.height; ++row) {
    const std::array<std::uint8_t, 4> marker{
        ReadByte(stream, path), ReadByte(stream, path), ReadByte(stream, path),
        ReadByte(stream, path)};
    const auto encoded_width =
        (static_cast<std::uint32_t>(marker[2]) << 8U) | marker[3];
    if (marker[0] != 2 || marker[1] != 2 || encoded_width != result.width) {
      Fail(path, "unsupported or inconsistent scanline encoding");
    }
    for (std::uint32_t channel = 0; channel < 4; ++channel) {
      std::uint32_t column{};
      while (column < result.width) {
        const auto code = ReadByte(stream, path);
        if (code > 128) {
          const auto count = static_cast<std::uint32_t>(code - 128);
          if (count == 0 || count > result.width - column) {
            Fail(path, "invalid RLE run");
          }
          const auto value = ReadByte(stream, path);
          std::fill_n(scanline.begin() + channel * result.width + column,
              count, value);
          column += count;
        } else {
          const auto count = static_cast<std::uint32_t>(code);
          if (count == 0 || count > result.width - column) {
            Fail(path, "invalid RLE literal");
          }
          ReadBytes(stream,
              scanline.data() + channel * result.width + column, count,
              path);
          column += count;
        }
      }
    }

    projection.AddRow(row, [&](std::uint32_t column) {
      const std::array<std::uint8_t, 4> rgbe{
          scanline[column], scanline[result.width + column],
          scanline[2U * result.width + column],
          scanline[3U * result.width + column]};
      if (rgbe_pixels != nullptr) {
        pixels.insert(pixels.end(), rgbe.begin(), rgbe.end());
      }
      return DecodeRgbe(rgbe.data());
    });
  }
  if (rgbe_pixels != nullptr) {
    *rgbe_pixels = std::move(pixels);
  }
  return projection.Finish();
}

DiffuseEnvironment ProjectDiffuseEnvironment(std::uint32_t width,
    std::uint32_t height, std::span<const std::uint8_t> rgbe_pixels) {
  if (width == 0 || height == 0 || rgbe_pixels.size() % 4 != 0 ||
      static_cast<std::uint64_t>(width) * height != rgbe_pixels.size() / 4) {
    throw RendererError(RendererErrorCode::InvalidRequest,
        "project diffuse environment", "invalid dimensions or RGBE pixel count");
  }
  if (width == 1 && height == 1) {
    auto result = UniformDiffuseEnvironment();
    const auto radiance = DecodeRgbe(rgbe_pixels.data());
    auto& constant = result.coefficients.front();
    constant = {constant.x * radiance.x, constant.y * radiance.y,
        constant.z * radiance.z, 0.0F};
    return result;
  }
  DiffuseProjection projection(width, height);
  for (std::uint32_t row = 0; row < height; ++row) {
    const auto* row_pixels = rgbe_pixels.data() + static_cast<std::size_t>(row) * width * 4;
    projection.AddRow(row, [row_pixels](std::uint32_t column) {
      return DecodeRgbe(row_pixels + static_cast<std::size_t>(column) * 4);
    });
  }
  return projection.Finish();
}

Vec3 EvaluateDiffuseEnvironment(const DiffuseEnvironment& environment,
    const Vec3& normal) {
  const auto length = std::sqrt(normal.x * normal.x + normal.y * normal.y +
                                normal.z * normal.z);
  if (length <= 0.0F) {
    return {};
  }
  const auto basis = ShBasis(normal.x / length, normal.y / length,
      normal.z / length);
  Vec3 result;
  for (std::size_t coefficient = 0; coefficient < basis.size();
      ++coefficient) {
    result.x += static_cast<float>(basis[coefficient]) *
                environment.coefficients[coefficient].x;
    result.y += static_cast<float>(basis[coefficient]) *
                environment.coefficients[coefficient].y;
    result.z += static_cast<float>(basis[coefficient]) *
                environment.coefficients[coefficient].z;
  }
  return result;
}

DiffuseEnvironment UniformDiffuseEnvironment() {
  // The constant L=1 projects to 1/Y00 and the Lambert convolution leaves it unchanged.
  const auto coefficient = static_cast<float>(1.0 / ShBasis(0.0, 0.0, 0.0)[0]);
  return {1, 1, {Vec4{coefficient, coefficient, coefficient, 0.0F}}};
}

DiffuseEnvironment PackagedDiffuseEnvironment() {
  // environment.hdr SHA-256:
  // 4897697c757edc524dc9b7bcc692e8e05a7f02dbede3e30d2291dc0831dece17
  return {1024, 512, {
      Vec4{0.947761416F, 1.00647175F, 1.12809479F, 0.0F},
      Vec4{0.417900145F, 0.473879695F, 0.577024102F, 0.0F},
      Vec4{0.325469345F, 0.341748059F, 0.369059116F, 0.0F},
      Vec4{-0.294570357F, -0.322227687F, -0.367371589F, 0.0F},
      Vec4{-0.186782375F, -0.193992704F, -0.205429792F, 0.0F},
      Vec4{0.213561147F, 0.220405206F, 0.231248274F, 0.0F},
      Vec4{-0.0461782999F, -0.0449634455F, -0.0430846624F, 0.0F},
      Vec4{-0.11642199F, -0.120903037F, -0.1279618F, 0.0F},
      Vec4{-0.108191431F, -0.107941866F, -0.10881608F, 0.0F},
  }};
}

} // namespace merlin::render
