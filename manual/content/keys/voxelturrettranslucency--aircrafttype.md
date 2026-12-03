---
key: VoxelTurretTranslucency
scope: aircrafttype
label: Voxel turret sections
when_omitted:
  kind: value
  value: "0% translucency for every turret section"
---

Each comma-separated entry sets the translucency of one voxel-turret section in `.VXL` layer order, starting at index `0`. Values are `0`, `25`, `50`, `75`, or `100`: `0` leaves the section opaque, while `100` makes it invisible. Invalid entries use `0`, and entries beyond the model's section count are ignored. Voxel projectiles and voxel animations do not use this setting; see [Voxel section translucency](/systems/voxel-section-translucency/) for object-type coverage and other rendering limits.

```ini title="art.ini"
[MYTANK]
VoxelTurretTranslucency=0,50
```

This leaves the first turret section opaque and fades the second by 50%.
