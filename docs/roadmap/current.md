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

- Validate generated, textured Standard Surface, glTF PBR and OpenPBR on Vulkan and Metal with
  matched fixtures. Track Metal target compilation and native Metal execution
  independently. Use the Open Chess Set to exercise the supported Hydra
  inputs, including material edits and recovery after unsupported inputs or
  missing resources.
- Extend the Vulkan texture color-space and tangent-space normal checks to
  native Metal. The generated contract supports UV0 and a direct `normalmap`
  with the renderer's tangent frame. Additional UV sets and height-based
  `bump` are outside the supported subset.
- Qualify an opt-in Hydra route for the generated subset with explicit fallback
  to handwritten Forward. Exercise missing, unsupported, and restored inputs
  and record the selected path and fallback reason.
- Measure first-frame and steady-state cost, confirming reuse of generated
  artifacts and pipelines for parameter-only edits and texture changes. Use
  the measured costs to prioritize asynchronous compilation, artifact and
  pipeline cache work, and material resource residency.
- Before closing the milestone, run generation, target reflection,
  install-tree consumption, and image regressions on the claimed paths.
  Record the supported surface inputs and each verified backend and
  host configuration in the [support matrix](../reference/support-matrix.md).

## v0.19.0 — Temporal Gaussian reuse

- Establish the compatibility rules for `PreprocessOnly` reuse and verify
  exact output across scene, camera, and target changes.
  [Gaussian rendering design](../design/gaussian-rendering.md#temporal-gaussian-reuse)
