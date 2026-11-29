# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.1 — Forward shadow rendering

- Render a single directional shadow map for opaque Mesh casters in Vulkan and
  Metal Forward. Hydra lights use USD `ShadowAPI`.
- Verify per-light attenuation, caster and light edits, and stable camera depth
  and picking on the native and usdview paths.
  [Directional shadow contract](../design/forward-lighting.md#directional-shadows)

## v0.19.0 — Temporal Gaussian reuse

- Establish the compatibility rules for `PreprocessOnly` reuse and verify
  exact output across scene, camera, and target changes.
  [Gaussian rendering design](../design/gaussian-rendering.md#temporal-gaussian-reuse)
