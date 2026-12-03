---
title: Per-section voxel translucency
category: feature
release: 0.3.0
targets:
- type: system
  id: voxel-section-translucency
  effect: added
- type: key
  id: VoxelBodyTranslucency
  effect: added
- type: key
  id: VoxelTurretTranslucency
  effect: added
- type: key
  id: VoxelBarrelTranslucency
  effect: added
credit:
- Orac
---

Art.ini can now set translucency independently for each section of a voxel object's body, turret, and barrel. The lists follow each model's `.VXL` layer order; voxel projectiles and voxel-animation effects do not use section translucency.
