#include <merlin/render/forward_lighting.hpp>
#include <merlin/render/backend.hpp>
#include <merlin/render/specular_environment.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <tuple>

namespace merlin::render {

std::vector<std::size_t> PrepareForwardBlendedDraws(
    const extraction::FrameSnapshot& snapshot) {
  if (std::none_of(snapshot.materials.begin(), snapshot.materials.end(),
          [](const auto& material) { return material.alpha_mode == AlphaMode::Blended; })) {
    return {};
  }
  struct BlendedDraw {
    float view_z;
    std::uint64_t instance;
    std::uint64_t draw;
    std::size_t index;
  };
  std::vector<BlendedDraw> draws;
  for (std::size_t i = 0; i < snapshot.draws.size(); ++i) {
    const auto& draw = snapshot.draws[i];
    if (draw.material_index >= snapshot.materials.size() ||
        draw.geometry_index >= snapshot.geometries.size() ||
        draw.instance_index >= snapshot.instances.size() ||
        snapshot.materials[draw.material_index].alpha_mode != AlphaMode::Blended) {
      continue;
    }
    const auto& instance = snapshot.instances[draw.instance_index];
    if (!instance.visible) {
      continue;
    }
    const auto& bounds = snapshot.geometries[draw.geometry_index].position_bounds;
    Vec3 center{};
    if (bounds) {
      center = {std::midpoint(bounds->minimum.x, bounds->maximum.x),
          std::midpoint(bounds->minimum.y, bounds->maximum.y),
          std::midpoint(bounds->minimum.z, bounds->maximum.z)};
    }
    const auto matrix = MultiplyForwardMatrices(snapshot.view, instance.transform);
    const auto& m = matrix.values;
    const auto z = m[2] * center.x + m[6] * center.y + m[10] * center.z + m[14];
    draws.push_back({std::isfinite(z) ? z : 0.0F, instance.instance, draw.draw, i});
  }
  std::sort(draws.begin(), draws.end(), [](const auto& a, const auto& b) {
    return std::tie(a.view_z, a.instance, a.draw, a.index) <
        std::tie(b.view_z, b.instance, b.draw, b.index);
  });
  std::vector<std::size_t> indices;
  indices.reserve(draws.size());
  for (const auto& draw : draws) {
    indices.push_back(draw.index);
  }
  return indices;
}

namespace {

void ValidateLightEnergy(const extraction::LightRecord& light,
    const char* operation, const char* kind) {
  const auto nonnegative_finite = [](float value) {
    return std::isfinite(value) && value >= 0.0F;
  };
  if (!nonnegative_finite(light.intensity) ||
      !nonnegative_finite(light.color.x) ||
      !nonnegative_finite(light.color.y) ||
      !nonnegative_finite(light.color.z)) {
    throw RendererError(RendererErrorCode::InvalidRequest, operation,
        std::string(kind) + " light " + std::to_string(light.light) +
            " requires finite, nonnegative color and intensity.");
  }
}

Vec3 AxisTowardLight(const Mat4& transform) {
  // Normalize in double precision so finite float axes at either end of the
  // range do not overflow/underflow when squared.
  const double x = transform.values[8];
  const double y = transform.values[9];
  const double z = transform.values[10];
  const auto length = std::hypot(x, y, z);
  if (std::isfinite(length) && length > 0.0) {
    return {static_cast<float>(x / length), static_cast<float>(y / length),
        static_cast<float>(z / length)};
  }
  return {0.0F, 0.0F, 1.0F};
}

ForwardDirectionalLighting PackDirectionalLight(
    const extraction::LightRecord* selected) {
  if (selected == nullptr) {
    return {};
  }
  ValidateLightEnergy(*selected, "extract Forward directional lighting", "Directional");
  const auto axis = AxisTowardLight(selected->transform);
  return {{axis.x, axis.y, axis.z, selected->intensity}, selected->color,
      selected->light};
}

ForwardDirectionalLighting PackPositionalLight(const extraction::LightRecord& light) {
  const bool rect = light.type == LightType::Rect;
  const bool spot = light.type == LightType::Spot;
  const bool disk = light.type == LightType::Disk;
  const auto* kind = rect ? "Rectangle" : disk ? "Disk" : spot ? "Spot" : "Point";
  const auto* operation = rect ? "extract Forward rectangle lighting" :
      disk ? "extract Forward disk lighting" :
      spot ? "extract Forward spot lighting" : "extract Forward point lighting";
  ValidateLightEnergy(light, operation, kind);
  const auto& transform = light.transform.values;
  if (!std::isfinite(transform[12]) || !std::isfinite(transform[13]) ||
      !std::isfinite(transform[14])) {
    throw RendererError(RendererErrorCode::InvalidRequest, operation,
        std::string(kind) + " light " + std::to_string(light.light) +
            " requires a finite position.");
  }
  return {{transform[12], transform[13], transform[14], light.intensity},
      light.color, light.light};
}

Vec4 PackSpotCone(const extraction::LightRecord& light, float& inner_angle) {
  const auto cone = light.spot_cone;
  if (!std::isfinite(cone.angle_degrees) || cone.angle_degrees < 0.0F ||
      cone.angle_degrees > 180.0F || !std::isfinite(cone.softness)) {
    throw RendererError(RendererErrorCode::InvalidRequest,
        "extract Forward spot lighting",
        "Spot light " + std::to_string(light.light) +
            " requires a cone angle in [0, 180] and finite softness.");
  }
  const auto axis = AxisTowardLight(light.transform);
  const float outer_angle = cone.angle_degrees * (std::numbers::pi_v<float> / 180.0F);
  inner_angle = outer_angle * (1.0F - std::clamp(cone.softness, 0.0F, 1.0F));
  return {axis.x, axis.y, axis.z, outer_angle};
}

std::optional<ForwardDirectionalShadow> PrepareDirectionalShadow(
    const extraction::FrameSnapshot& snapshot, Vec4 axis, std::size_t light_slot) {
  // Light-space depth increases along the emission direction. Choose the
  // reference axis away from the pole so the orthonormal basis stays stable.
  const auto cross = [](Vec3 a, Vec3 b) {
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
  };
  const Vec3 depth{-axis.x, -axis.y, -axis.z};
  auto right = cross(std::abs(axis.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, depth);
  const auto length = std::hypot(right.x, right.y, right.z);
  right = {right.x / length, right.y / length, right.z / length};
  const std::array basis{right, cross(depth, right), depth};
  constexpr auto infinity = std::numeric_limits<double>::infinity();
  std::array minimum{infinity, infinity, infinity};
  std::array maximum{-infinity, -infinity, -infinity};
  ForwardDirectionalShadow shadow;
  for (std::size_t i = 0; i < snapshot.draws.size(); ++i) {
    const auto& draw = snapshot.draws[i];
    if (draw.instance_index >= snapshot.instances.size() ||
        draw.geometry_index >= snapshot.geometries.size() ||
        draw.material_index >= snapshot.materials.size()) {
      continue;
    }
    const auto& instance = snapshot.instances[draw.instance_index];
    const auto& mesh = snapshot.geometries[draw.geometry_index];
    if (!instance.visible || !mesh.indices || mesh.indices->empty() || !mesh.vertices ||
        mesh.vertices->empty()) {
      continue;
    }
    auto bounds = mesh.position_bounds;
    if (!bounds) {
      // Native callers may supply snapshots directly, without cached bounds.
      bounds = extraction::MeshPositionBounds{mesh.vertices->front().position,
          mesh.vertices->front().position};
      for (const auto& vertex : *mesh.vertices) {
        const auto p = vertex.position;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
          bounds.reset();
          break;
        }
        bounds->minimum = {std::min(bounds->minimum.x, p.x),
            std::min(bounds->minimum.y, p.y), std::min(bounds->minimum.z, p.z)};
        bounds->maximum = {std::max(bounds->maximum.x, p.x),
            std::max(bounds->maximum.y, p.y), std::max(bounds->maximum.z, p.z)};
      }
    }
    const auto& m = instance.transform.values;
    if (!bounds || m[3] != 0.0F || m[7] != 0.0F || m[11] != 0.0F || m[15] != 1.0F ||
        !std::all_of(m.begin(), m.end(), [](float value) { return std::isfinite(value); })) {
      continue;
    }
    const auto& lo = bounds->minimum;
    const auto& hi = bounds->maximum;
    for (std::size_t row = 0; row < basis.size(); ++row) {
      const auto axis = basis[row];
      const auto project = [&](std::size_t col) {
        return double(axis.x) * m[col * 4] + double(axis.y) * m[col * 4 + 1] +
            double(axis.z) * m[col * 4 + 2];
      };
      const std::array coefficients{project(0), project(1), project(2)};
      const auto corner = [&](Vec3 positive, Vec3 negative) {
        return project(3) + coefficients[0] * (coefficients[0] >= 0 ? positive.x : negative.x) +
            coefficients[1] * (coefficients[1] >= 0 ? positive.y : negative.y) +
            coefficients[2] * (coefficients[2] >= 0 ? positive.z : negative.z);
      };
      minimum[row] = std::min(minimum[row], corner(lo, hi));
      maximum[row] = std::max(maximum[row], corner(hi, lo));
    }
    const auto& material = snapshot.materials[draw.material_index];
    if (material.alpha_mode == AlphaMode::Opaque && !material.module &&
        !IsForwardTransmissiveMaterial(material, mesh.has_texcoords)) {
      shadow.casters.push_back(i);
    }
  }
  if (shadow.casters.empty()) {
    return std::nullopt;
  }
  // A square footprint gives equal world-space texel sizes. Pad the fitted
  // bounds so the filter footprint stays inside the map at the fitted edges.
  const double span = std::max({maximum[0] - minimum[0], maximum[1] - minimum[1], 1e-6});
  const double texel = span / (kForwardShadowMapSize - 4);
  const double xy_scale = 2.0 / (texel * kForwardShadowMapSize);
  const double z_range = maximum[2] - minimum[2] + 4.0 * texel;
  auto& clip = shadow.world_to_shadow.values;
  for (std::size_t row = 0; row < basis.size(); ++row) {
    const auto scale = row < 2 ? xy_scale : 1.0 / z_range;
    clip[row] = static_cast<float>(scale * basis[row].x);
    clip[row + 4] = static_cast<float>(scale * basis[row].y);
    clip[row + 8] = static_cast<float>(scale * basis[row].z);
    clip[row + 12] = static_cast<float>(row < 2
            ? -0.5 * (minimum[row] + maximum[row]) * scale
            : -(minimum[row] - 2.0 * texel) * scale);
  }
  if (!std::all_of(clip.begin(), clip.end(), [](float value) { return std::isfinite(value); }) ||
      texel > std::numeric_limits<float>::max()) {
    return std::nullopt;
  }
  shadow.parameters = {static_cast<float>(light_slot + 1), static_cast<float>(texel),
      static_cast<float>(texel / z_range), 0.0F};
  return shadow;
}

// Invert the frame transform once when positions must be reconstructed in
// Forward fragments. Pivoting in double precision handles both camera types.
Mat4 InvertViewProjection(const Mat4& matrix) {
  const auto invalid = [] {
    return RendererError(RendererErrorCode::InvalidRequest,
        "prepare Forward world positions",
        "Point lights, spot lights and directional shadows require a finite float inverse of the view-projection.");
  };
  std::array<std::array<double, 8>, 4> rows{};
  for (std::size_t row = 0; row < 4; ++row) {
    for (std::size_t col = 0; col < 4; ++col) {
      rows[row][col] = matrix.values[col * 4 + row];
      if (!std::isfinite(rows[row][col])) {
        throw invalid();
      }
    }
    rows[row][row + 4] = 1.0;
  }
  for (std::size_t col = 0; col < 4; ++col) {
    const auto pivot = std::max_element(rows.begin() + col, rows.end(),
        [col](const auto& a, const auto& b) {
          return std::abs(a[col]) < std::abs(b[col]);
        });
    std::iter_swap(rows.begin() + col, pivot);
    const auto scale = rows[col][col];
    if (scale == 0.0) {
      throw invalid();
    }
    for (auto& value : rows[col]) {
      value /= scale;
    }
    for (std::size_t row = 0; row < 4; ++row) {
      if (row == col) {
        continue;
      }
      const auto factor = rows[row][col];
      for (std::size_t i = 0; i < rows[row].size(); ++i) {
        rows[row][i] -= factor * rows[col][i];
      }
    }
  }
  Mat4 inverse;
  for (std::size_t row = 0; row < 4; ++row) {
    for (std::size_t col = 0; col < 4; ++col) {
      const auto value = rows[row][col + 4];
      if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max()) {
        throw invalid();
      }
      inverse.values[col * 4 + row] = static_cast<float>(value);
    }
  }
  return inverse;
}

// At a given NDC position, the viewing ray is the intersection of the
// two planes rowX - ndcX * rowW and rowY - ndcY * rowW. Expanding their
// cross product gives three coefficients linear in clip X, Y and W.
std::array<Vec4, 3> ClipToViewDirection(const Mat4& view_projection) {
  const auto row = [&](std::size_t i) {
    return Vec3{view_projection.values[i], view_projection.values[4 + i],
        view_projection.values[8 + i]};
  };
  const auto cross = [](const Vec3& a, const Vec3& b) {
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x};
  };
  const auto x = row(0);
  const auto y = row(1);
  const auto z = row(2);
  const auto w = row(3);
  const auto center = cross(x, y);
  const auto depth = (w.x != 0.0F || w.y != 0.0F || w.z != 0.0F) ? w : z;
  const auto alignment = center.x * depth.x + center.y * depth.y +
                         center.z * depth.z;
  const auto sign = alignment > 0.0F ? -1.0F : 1.0F;
  const auto pack = [sign](const Vec3& coefficient) {
    return Vec4{sign * coefficient.x, sign * coefficient.y,
        sign * coefficient.z, 0.0F};
  };
  return {pack(cross(y, w)), pack(cross(w, x)), pack(center)};
}

} // namespace

DomeDrawConstants PackDomeDrawConstants(const ForwardDomeLight& dome) {
  return {dome.clip_to_environment, {dome.radiance_scale.x,
      dome.radiance_scale.y, dome.radiance_scale.z, 0.0F}};
}

ForwardDirectionalLighting ExtractForwardDirectionalLighting(
    const extraction::FrameSnapshot& snapshot) {
  const extraction::LightRecord* selected = nullptr;
  for (const auto& light : snapshot.lights) {
    if (light.type == LightType::Directional &&
        (selected == nullptr || light.light < selected->light)) {
      selected = &light;
    }
  }
  return PackDirectionalLight(selected);
}

namespace {

std::optional<ForwardAreaLight> PackForwardAreaLight(const Mat4& transform,
    double u, double v, bool normalize, float diffuse_weight, float specular_weight,
    float intensity, LightType type) {
  const auto nonnegative_finite = [](float value) {
    return std::isfinite(value) && value >= 0.0F;
  };
  if (!std::isfinite(u) || u <= 0.0 || !std::isfinite(v) || v <= 0.0 ||
      !nonnegative_finite(intensity) || !nonnegative_finite(diffuse_weight) ||
      !nonnegative_finite(specular_weight)) {
    return std::nullopt;
  }
  const auto& m = transform.values;
  const std::array x{m[0] * u, m[1] * u, m[2] * u};
  const std::array y{m[4] * v, m[5] * v, m[6] * v};
  const std::array n{x[1] * y[2] - x[2] * y[1],
      x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]};
  const auto length = std::hypot(n[0], n[1], n[2]);
  const auto alignment = n[0] * m[8] + n[1] * m[9] + n[2] * m[10];
  if (!std::isfinite(length) || length <= 0.0 ||
      !std::isfinite(alignment) || alignment == 0.0) {
    return std::nullopt;
  }
  const bool disk = type == LightType::Disk;
  const auto area = (disk ? std::numbers::pi : 4.0) * length;
  const auto response = intensity * (normalize ? 1.0 : area);
  const auto diffuse = response * diffuse_weight;
  const auto specular = response * specular_weight * std::numbers::pi;
  const auto representable = [](double value) {
    return std::abs(value) <= std::numeric_limits<float>::max();
  };
  if (!std::ranges::all_of(x, representable) || !std::ranges::all_of(y, representable) ||
      !representable(diffuse) || !representable(specular)) {
    return std::nullopt;
  }
  // Mirrored transforms still emit from the side pointed to by transformed -Z.
  const auto normal_scale = (alignment > 0.0 ? -1.0 : 1.0) / length;
  const auto pack = [](const std::array<double, 3>& xyz, double w) {
    return Vec4{static_cast<float>(xyz[0]), static_cast<float>(xyz[1]),
        static_cast<float>(xyz[2]), static_cast<float>(w)};
  };
  return ForwardAreaLight{pack(x, diffuse), pack(y, specular),
      pack({n[0] * normal_scale, n[1] * normal_scale, n[2] * normal_scale},
          disk ? 2.0 : 1.0)};
}

} // namespace

std::optional<ForwardAreaLight> PackForwardRectLight(
    const Mat4& transform, const RectLightShape& shape, float intensity) {
  return PackForwardAreaLight(transform, 0.5 * shape.width, 0.5 * shape.height,
      shape.normalize, shape.diffuse, shape.specular, intensity, LightType::Rect);
}

std::optional<ForwardAreaLight> PackForwardDiskLight(
    const Mat4& transform, const DiskLightShape& shape, float intensity) {
  return PackForwardAreaLight(transform, shape.radius, shape.radius,
      shape.normalize, shape.diffuse, shape.specular, intensity, LightType::Disk);
}

ForwardLighting PrepareForwardLighting(const extraction::FrameSnapshot& snapshot,
    const std::array<Vec4, 9>& default_environment,
    const ForwardLightingSettings& settings, bool prepare_shadows) {
  ForwardLighting result;
  const auto view_projection = MultiplyForwardMatrices(snapshot.projection, snapshot.view);
  result.clip_to_view_direction = ClipToViewDirection(view_projection);
  if (!settings.explicit_lights && !settings.dome) {
    result.primary = ExtractForwardDirectionalLighting(snapshot);
    result.environment = default_environment;
    return result;
  }

  std::vector<const extraction::LightRecord*> lights;
  for (const auto& light : snapshot.lights) {
    if (light.type == LightType::Directional || light.type == LightType::Point ||
        light.type == LightType::Spot || light.type == LightType::Rect ||
        light.type == LightType::Disk) {
      lights.push_back(&light);
    }
  }
  const auto count = std::min(lights.size(), kForwardDirectLightCount);
  std::partial_sort(lights.begin(), lights.begin() + count, lights.end(),
      [](const auto* a, const auto* b) { return a->light < b->light; });
  result.primary.direction_intensity.w = 0.0F;
  unsigned positional_mask = 0;
  for (std::size_t i = 0; i < count; ++i) {
    const auto* source = lights[i];
    const bool positional = source->type != LightType::Directional;
    const auto light = positional ? PackPositionalLight(*source) : PackDirectionalLight(source);
    if (prepare_shadows && !positional && source->shadow_enabled && source->intensity > 0.0F &&
        (source->color.x > 0.0F || source->color.y > 0.0F || source->color.z > 0.0F)) {
      result.shadow = PrepareDirectionalShadow(snapshot, light.direction_intensity, i);
      prepare_shadows = false;
    }
    if (positional) {
      positional_mask |= 1U << i;
      const bool disk = source->type == LightType::Disk;
      if (source->type == LightType::Rect || disk) {
        const auto area = disk
            ? PackForwardDiskLight(source->transform, source->disk_shape, source->intensity)
            : PackForwardRectLight(source->transform, source->rect_shape, source->intensity);
        if (!area) {
          throw RendererError(RendererErrorCode::InvalidRequest,
              disk ? "extract Forward disk lighting" : "extract Forward rectangle lighting",
              std::string(disk ? "Disk" : "Rectangle") + " light " + std::to_string(source->light) +
                  " requires finite nondegenerate extents and representable energy.");
        }
        result.area_lights[i] = *area;
      } else if (source->type == LightType::Spot) {
        result.spot_light_cones[i] = PackSpotCone(*source, result.spot_light_inner_angles[i]);
      } else {
        result.spot_light_cones[i].w = -1.0F;
      }
    }
    if (i == 0) {
      result.primary = light;
    } else {
      result.additional_directions[i - 1] = light.direction_intensity;
      result.additional_colors[i - 1] = {
          light.color.x, light.color.y, light.color.z, 0.0F};
    }
  }
  result.policy = {settings.dome ? 1.0F : 0.0F, 1.0F,
      count > 0 ? static_cast<float>(count - 1) : 0.0F,
      static_cast<float>(positional_mask)};
  if (positional_mask != 0 || result.shadow) {
    result.clip_to_world = InvertViewProjection(view_projection);
  }
  if (settings.dome) {
    const auto& dome = *settings.dome;
    result.world_to_environment = dome.world_to_environment;
    if (dome.specular_texture.valid()) {
      const auto texture = std::find_if(snapshot.textures.begin(), snapshot.textures.end(),
          [&](const auto& record) { return record.texture == dome.specular_texture.value(); });
      if (texture == snapshot.textures.end() ||
          texture->width != kSpecularEnvironmentWidth ||
          texture->height != kSpecularEnvironmentHeight ||
          texture->format != TextureFormat::Rgba8Unorm) {
        throw RendererError(RendererErrorCode::InvalidRequest,
            "prepare Forward specular environment",
            "dome requires a specular environment atlas in the snapshot");
      }
      result.specular_texture = dome.specular_texture;
      const auto& rgb = dome.radiance_scale;
      result.specular_environment_scale = {rgb.x, rgb.y, rgb.z,
          rgb.x != 0.0F || rgb.y != 0.0F || rgb.z != 0.0F ? 1.0F : 0.0F};
    }
    for (std::size_t i = 0; i < result.environment.size(); ++i) {
      const auto& coefficient = dome.diffuse_environment[i];
      result.environment[i] = {coefficient.x * dome.radiance_scale.x,
          coefficient.y * dome.radiance_scale.y,
          coefficient.z * dome.radiance_scale.z, 0.0F};
    }
  }
  return result;
}

Mat4 MultiplyForwardMatrices(const Mat4& lhs, const Mat4& rhs) {
  Mat4 result;
  result.values.fill(0.0F);
  for (std::size_t column = 0; column < 4; ++column) {
    for (std::size_t row = 0; row < 4; ++row) {
      for (std::size_t inner = 0; inner < 4; ++inner) {
        result.values[column * 4U + row] +=
            lhs.values[inner * 4U + row] * rhs.values[column * 4U + inner];
      }
    }
  }
  return result;
}

std::array<Vec4, 3> ForwardNormalMatrix(const Mat4& transform) {
  const Vec3 column0{transform.values[0], transform.values[1],
      transform.values[2]};
  const Vec3 column1{transform.values[4], transform.values[5],
      transform.values[6]};
  const Vec3 column2{transform.values[8], transform.values[9],
      transform.values[10]};
  const auto cross = [](const Vec3& lhs, const Vec3& rhs) {
    return Vec3{lhs.y * rhs.z - lhs.z * rhs.y, lhs.z * rhs.x - lhs.x * rhs.z,
        lhs.x * rhs.y - lhs.y * rhs.x};
  };
  const auto cofactor0 = cross(column1, column2);
  const auto cofactor1 = cross(column2, column0);
  const auto cofactor2 = cross(column0, column1);
  const auto determinant = column0.x * cofactor0.x + column0.y * cofactor0.y +
                           column0.z * cofactor0.z;
  if (std::abs(determinant) <= 1.0e-20F) {
    return {Vec4{1.0F, 0.0F, 0.0F, 0.0F}, Vec4{0.0F, 1.0F, 0.0F, 0.0F},
        Vec4{0.0F, 0.0F, 1.0F, 0.0F}};
  }
  const auto scale = 1.0F / determinant;
  return {
      Vec4{cofactor0.x * scale, cofactor0.y * scale, cofactor0.z * scale, 0.0F},
      Vec4{cofactor1.x * scale, cofactor1.y * scale, cofactor1.z * scale, 0.0F},
      Vec4{cofactor2.x * scale, cofactor2.y * scale, cofactor2.z * scale,
          0.0F}};
}

} // namespace merlin::render
