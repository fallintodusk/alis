# Review terrain adjustment requests from generated objects

**Status: DONE.** Closed on 2026-12-21 as already covered by existing work.

[Building Assembly's site checks, step 3](../../00_current/20261112-1332_world_extend_building_assembly.md#automating-building-site-checks)
already require a real entrance failure after fitting the building to the
ground. The same traversal must then pass on the corrected terrain. That
check remains open until an eligible site is found.

The [terrain contract](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#terrain-and-feature-separation)
keeps ground changes under one owner. No case was identified that requires
extending the [existing dry terrain correction](../../../tools/World/CanonicalCompilation/terrain_refinement.md#authored-dry-terrain).
This review added no automatic terrain adjustment.
