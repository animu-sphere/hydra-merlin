# Current

Active and immediately next work only. Shipped changes are in the
[changelog](../../CHANGELOG.md). Current support is in the
[support matrix](../reference/support-matrix.md).

Deferred work and future milestones are in the [backlog](backlog.md).

## v0.18.0 — High-resolution Gaussian tiles

- Integrate opt-in Metal direct child lists for the measured 7680×4320
  profile with an effective 16,000,000-pair budget. Use flat scheduling by
  default and when the direct pipelines or scratch allocation are unavailable.
  Report the selected schedule and overflow reason. Preserve viewport image
  parity and the complete GPU sorted draw on coarse, child-list, and
  padded-span overflow. See the
  [selector evaluation](../reports/delivery-history.md#hgimetal-8k-gaussian-tile-scheduling-selector--2026-11-29)
  and the
  [Gaussian design](../design/gaussian-rendering.md#high-resolution-hierarchical-tiles).
