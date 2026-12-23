# Qualify authored Landscape work

**Cancelled on 2026-12-21.** The historical requests do not identify a
current map and affected actors where the problem can be reproduced.
Commit `d2caf2010d` removed `KazanMain_StartLocation.umap` on 2025-12-30.
No tracked map matches `Test_2`, and `Persistent` alone does not identify
the target. The landmarks do not establish that the reports concern City17.

The requests covered moving a Landscape actor, replacing ground layers,
aligning shops with terrain, correcting asphalt gaps, tiling and spline
orientation, and researching terrain and intersection tools.

- [Terrain ownership](../../../Plugins/World/ProjectWorld/docs/world_partition.md#generated-terrain-representation)
  separates City17's authored Landscape from the Mesh Terrain used by
  generated Kazan and Manhattan.
- The [Building Assembly plan](../../00_current/20261112-1332_world_extend_building_assembly.md#automating-building-site-checks)
  covers foundation support and entrance access for generated buildings.
- The [road material work](../../01_done/world/20261117-1046_world_fix_close_surface_repetition.md)
  addressed close-range repetition. It did not verify the reported gaps or
  spline rotation at the original locations.

The original defects remain unverified. Revisit an individual issue if it
can be reproduced on a supported map with a specific location and expected
result.
