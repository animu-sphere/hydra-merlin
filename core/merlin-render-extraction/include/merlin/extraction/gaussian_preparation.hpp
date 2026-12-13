#pragma once

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include <merlin/core/types.hpp>
#include <merlin/extraction/frame_snapshot.hpp>

namespace merlin::extraction {

using GaussianPrimIds = std::unordered_map<std::uint64_t, std::uint32_t>;

[[nodiscard]] inline std::uint32_t GaussianPrimId(
    const GaussianPrimIds& ids, std::uint64_t resource) {
  const auto found = ids.find(resource);
  return found != ids.end() ? found->second
                            : static_cast<std::uint32_t>(resource);
}

struct GaussianPreparationOptions {
  std::uint32_t width{};
  std::uint32_t height{};
  // OpenUSD's Gaussian ellipsoid kernel uses a three-sigma extent.
  float sigma_extent{3.0F};
  // A sub-pixel low-pass floor keeps the inverse conic finite and prevents
  // point-sized kernels from disappearing between samples.
  float minimum_variance_pixels{0.25F};
  // Optional raster IDs, borrowed for the duration of PrepareGaussianFrame.
  const GaussianPrimIds* prim_ids{};
};

// Inputs to the CPU-prepared stream, including its packed picking IDs. Keep
// the immutable table alive so its identity cannot be recycled by an edit.
class GaussianPreparationKey {
public:
  GaussianPreparationKey(const FrameSnapshot& snapshot,
      const GaussianPreparationOptions& options);

  [[nodiscard]] bool Matches(const FrameSnapshot& snapshot,
      const GaussianPreparationOptions& options) const;

private:
  PersistentTable<GaussianRecord> gaussians_;
  Mat4 view_;
  Mat4 projection_;
  std::uint32_t width_{};
  std::uint32_t height_{};
  float sigma_extent_{};
  float minimum_variance_pixels_{};
  GaussianPrimIds prim_ids_;
};

struct PreparedGaussian {
  std::uint64_t resource{};
  std::uint32_t particle{};
  Vec2 center_pixels;
  // Inverse screen-space covariance, packed as xx, xy, yy. The raster stage
  // evaluates exp(-0.5 * dot(delta, conic * delta)).
  Vec3 inverse_conic;
  Vec3 radiance;
  float opacity{};
  float radius_pixels{};
  float depth{};
  float sort_key{};
  std::uint32_t prim_id{};
};

struct GaussianPreparationCounters {
  std::uint64_t candidate_count{};
  std::uint64_t visible_count{};
  std::uint64_t hidden_count{};
  std::uint64_t opacity_culled_count{};
  std::uint64_t frustum_culled_count{};
  std::uint64_t invalid_culled_count{};
  std::uint64_t sorted_count{};
  // A frame containing both authored sorting policies cannot compare their
  // native key domains globally. The CPU reference falls back to Z depth for
  // every participating resource and reports how many resources were affected.
  std::uint64_t sorting_policy_fallback_count{};
};

struct GaussianPreparationResult {
  std::vector<PreparedGaussian> gaussians;
  GaussianPreparationCounters counters;
};

// The one sorting policy every consumer of a frame must agree on. Z depth and
// camera distance are incomparable key domains, so a frame whose visible
// resources disagree is re-keyed to Z depth for all of them.
struct GaussianSortingPolicy {
  GaussianSortingMode mode{GaussianSortingMode::ZDepth};
  // Non-zero only for a mixed-policy frame: how many visible resources were
  // re-keyed, matching sorting_policy_fallback_count.
  std::uint64_t fallback_resource_count{};
};

// Shared by the CPU reference and the GPU preparation dispatch so both key
// their records identically; a per-record authored mode must never reach a
// global sort directly.
[[nodiscard]] GaussianSortingPolicy SelectGaussianSortingPolicy(
    const extraction::FrameSnapshot& snapshot);

// Evaluates the Graphdeco-compatible real spherical-harmonic basis used by
// OpenUSD Gaussian splats. Coefficients are ordered by increasing degree.
[[nodiscard]] Vec3 EvaluateGaussianRadiance(
    std::span<const Vec3> coefficients, std::uint32_t degree,
    Vec3 camera_to_particle_direction);

// Produces the deterministic CPU reference stream consumed by the CPU-sorted
// raster paths: local-to-camera transform, covariance projection, conservative
// viewport rejection, authored SH appearance, and back-to-front stable sort.
[[nodiscard]] GaussianPreparationResult PrepareGaussianFrame(
    const extraction::FrameSnapshot& snapshot,
    const GaussianPreparationOptions& options);

} // namespace merlin::extraction
