# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.1 — Forward shadow rendering

- Run the directional shadow fixtures on Apple GPU in native Metal and usdview
  Tier 0 and HgiMetal.
- Verify camera depth and picking across shadow edits in usdview. The lighting
  fixture's receiver pick fails after replacing the stage meshes with shadows
  disabled, so resolve the baseline pick before testing shadow parity.
  [Directional shadow contract](../design/forward-lighting.md#directional-shadows)

## v0.19.0 — Temporal Gaussian reuse

- Establish the compatibility rules for `PreprocessOnly` reuse and verify
  exact output across scene, camera, and target changes.
  [Gaussian rendering design](../design/gaussian-rendering.md#temporal-gaussian-reuse)
