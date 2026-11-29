# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.0 — High-resolution Gaussian tiles

- Evaluate whether Metal can select direct child lists from the 8K workload
  and tile-pair budget. Keep flat scheduling as the default while testing a
  selector for repeatable p95 and p99 gains on sparse and dense HgiMetal
  scenes. Preserve viewport image parity and the complete GPU sorted draw
  on coarse, child-list, and padded-span overflow. See the
  [host validation](../reports/delivery-history.md#hgimetal-direct-gaussian-child-list-validation--2026-11-29)
  and the
  [Gaussian design](../design/gaussian-rendering.md#high-resolution-hierarchical-tiles).
