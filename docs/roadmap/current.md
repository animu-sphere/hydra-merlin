# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.3 — Environment and area lighting

- Extend the shared Forward path from rectangles to one-sided disks with
  world-space area normalization and independent diffuse and specular weights.
- Load scene-linear lat-long OpenEXR dome textures through OpenUSD Hio for the
  shared diffuse, reflection, refraction, and background paths.
- Apply USD LightAPI color temperature to rectangle, disk, and dome lights
  during Hydra light synchronization.
- Exercise live light edits, invalid-input recovery, and presentation parity
  in the existing [Forward validation gates](../guides/forward-validation.md).

## v0.19.0 — Temporal Gaussian reuse

- Establish the compatibility rules for `PreprocessOnly` reuse and verify
  exact output across scene, camera, and target changes.
  [Gaussian rendering design](../design/gaussian-rendering.md#temporal-gaussian-reuse)
