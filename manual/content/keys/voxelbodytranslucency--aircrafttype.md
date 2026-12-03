---
key: VoxelBodyTranslucency
scope: aircrafttype
label: Voxel body sections
when_omitted:
  kind: value
  value: "0% translucency for every body section"
---

Each comma-separated entry sets the translucency of one body-model section in `.VXL` layer order, starting at index `0`. Values are `0`, `25`, `50`, `75`, or `100`: `0` leaves the section opaque, while `100` makes it invisible. Invalid entries use `0`, and entries beyond the model's section count are ignored. Voxel projectiles and voxel animations do not use this setting; see [Voxel section translucency](/systems/voxel-section-translucency/) for object-type coverage and other rendering limits.

```ini title="art.ini"
[MYTANK]
VoxelBodyTranslucency=0,25,50
```

This leaves the first body section opaque, fades the second by 25%, and fades the third by 50%.
