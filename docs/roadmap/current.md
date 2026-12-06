# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.4 — MaterialX Production Hardening

Handwritten Forward is the image reference. The generated path uses the
[MaterialX function boundary](../design/materialxgenslang-boundary.md) for
material evaluation and the [Forward validation gates](../guides/forward-validation.md)
for rendering evidence.

- Measure first-frame and steady-state costs on additional representative
  host scenes. Use stage timings to prioritize asynchronous compilation,
  artifact and pipeline cache work, and material resource residency.
- Before closing the milestone, run generation, target reflection,
  install-tree consumption, and image regressions on the claimed paths.
  Record the supported surface inputs and each verified backend and
  host configuration in the [support matrix](../reference/support-matrix.md).

## v0.19.0 — Temporal Gaussian reuse

- Establish the compatibility rules for `PreprocessOnly` reuse and verify
  exact output across scene, camera, and target changes.
  [Gaussian rendering design](../design/gaussian-rendering.md#temporal-gaussian-reuse)
