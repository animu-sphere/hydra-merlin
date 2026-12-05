#pragma once

#include <span>

#include <merlin/core/types.hpp>

namespace merlin::render {

inline constexpr std::uint32_t kSpecularEnvironmentWidth = 512;
inline constexpr std::uint32_t kSpecularEnvironmentHeight = 544;

// Encode finite, nonnegative scene-linear RGB for the Forward dome textures.
[[nodiscard]] std::array<std::uint8_t, 4> EncodeEnvironmentRgbe(Vec3 value);

// Builds the Forward atlas from a -Y +X lat-long Radiance image. Store the
// returned RGBA8 RGBE/BRDF atlas in the snapshot and pass its handle in the dome.
[[nodiscard]] TextureDescriptor BuildSpecularEnvironment(std::uint32_t width,
    std::uint32_t height, std::span<const std::uint8_t> rgbe_pixels);

} // namespace merlin::render
