# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.0 — High-resolution Gaussian tiles

- Validate the [Metal direct child-list prototype](../reports/delivery-history.md#metal-compact-gaussian-child-lists--2026-11-29)
  on representative HgiMetal scenes. Compare p95 and p99 with flat Exact and
  Adaptive on the same camera sequences, prioritizing 8K and checking where
  4K benefits repeat. Exercise coarse, child-list, and padded-span overflow
  and profile 1080p and 1440p before choosing a scheduling policy. See the
  [Gaussian design](../design/gaussian-rendering.md#high-resolution-hierarchical-tiles).
