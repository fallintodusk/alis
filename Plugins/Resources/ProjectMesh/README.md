# ProjectMesh

Reusable mesh resources and their physical contracts.

## Ownership

ProjectMesh is the home for independently reusable geometry, such as a box,
cylinder, panel, or standard frame. Bounds, pivots, sockets, and collision that
belong to the shared mesh travel with it. Reusable skeleton-family assets used for
animation follow [ProjectAnimation](../ProjectAnimation/README.md). A concrete
object's unique mesh and its composition stay with
[ProjectObject](../ProjectObject/README.md#design-specific-resources). World
placement and site fitting belong to the consuming domains.

See the [resource ownership rule](../../../docs/architecture/principles.md#resource-ownership).

## Manufacturing

Author a [module definition](Data/Modules/UnitBlock.json) using the
[mesh schema](Data/Schemas/mesh-module.schema.json). Dimensions and socket
positions are centimetres in mesh-local coordinates. Each box contributes
six UV-mapped faces and one simple collision box. Triangle collision follows
the visible geometry. The material slot accepts a consumer override.

Run the shared resource host from the repository root.

```powershell
scripts/ue/material/run_material_generation.ps1 -Domain Mesh -Mode Regenerate
scripts/ue/material/run_material_generation.ps1 -Domain Mesh -Mode Validate
```

ProjectMeshEditor saves one static mesh per resource ID under
`/ProjectMesh/Modules`. The [accepted manifest](Data/Manifests/Modules/accepted.json)
binds each definition's path and normalized source digest to the mesh object
path, build revision and exact package digest. The host owns exclusion and
rollback. Consumers save ordinary Unreal hard references, which the cooker follows.

On a clean public checkout, install the signed developer payload for that source
tag before running the commands above. Regeneration refuses a missing or
modified accepted package. The release includes the accepted module meshes
under the terms in the release notices. [Developer install](../../../scripts/git/mirror/README.md#developer-project-release)

Run `Project.Mesh.Generation.ModuleManufacturing` for the saved geometry,
socket, UV and collision checks. Run [the transaction test](Tests/verify_generation.py)
with Python for no-op, selective rebuild, refusal and recovery.
