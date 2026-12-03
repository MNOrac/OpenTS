---
title: Voxel section translucency
summary: Sets translucency independently for sections of a voxel model.
category: rendering-presentation
keys:
  - VoxelBodyTranslucency
  - VoxelTurretTranslucency
  - VoxelBarrelTranslucency
related:
  - type: key
    id: Voxel
  - type: format
    id: vxl-hva
---

Each list entry sets the translucency percentage of the `.VXL` layer at the same zero-based index: `0` leaves it opaque, `25` fades it by a quarter, `50` fades it by half, `75` leaves it a quarter visible, and `100` makes it invisible. Body, turret, and barrel models use separate lists, and their indices follow `.VXL` layer order rather than layer names or the current `.HVA` frame.

```ini title="art.ini"
[MYTANK]
VoxelBodyTranslucency=0,25,50
VoxelTurretTranslucency=0,50
VoxelBarrelTranslucency=0,75
```

In this example, the body model's second layer is quarter faded and its third is half faded. The turret's second layer is half faded, and the barrel's second layer is three-quarters faded.

These keys are read for the same object types as [`Voxel=yes`](/keys/voxel/), not only aircraft. A list affects a body, turret, or barrel only when the game draws that piece from a voxel model.

When any section has nonzero translucency, the engine draws the model sections separately and composites overlapping pixels from farthest to nearest. The blend uses the owning house's remap colors, and the final screen draw uses the engine's 25%, 50%, 75%, or full-opacity levels. Whole-object translucency combines with section translucency before the final level is chosen.

The lists do not affect voxel projectiles or voxel animations, which use separate draw paths. Units drawn through the eight-bit composite surface also do not preserve per-section translucency.
