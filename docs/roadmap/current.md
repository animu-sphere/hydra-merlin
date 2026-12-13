# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.19.0 — Temporal Gaussian reuse

- Run the CPU preparation reuse image regression on a Vulkan 1.4 device.
- Evaluate reuse of completed GPU sorted streams. Verify exact color, depth,
  and picking IDs across scene, camera, and target changes, and measure the
  preparation and sorting work saved.
  [Gaussian rendering design](../design/gaussian-rendering.md#temporal-gaussian-reuse)
