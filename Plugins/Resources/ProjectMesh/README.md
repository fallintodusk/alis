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

The plugin descriptor and `Source/` module own its executable surface.
