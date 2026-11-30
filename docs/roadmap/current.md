# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.2 — Forward Transparency & Transmission

- Use the shared [Forward composition contract](../design/forward-lighting.md#forward-transparency-and-gaussian-composition)
  for Vulkan and Metal. Validate source-over blending, opaque depth rejection,
  Gaussian ordering and picking, and opaque-only refraction capture.

## v0.19.0 — Temporal Gaussian reuse

- Establish the compatibility rules for `PreprocessOnly` reuse and verify
  exact output across scene, camera, and target changes.
  [Gaussian rendering design](../design/gaussian-rendering.md#temporal-gaussian-reuse)
