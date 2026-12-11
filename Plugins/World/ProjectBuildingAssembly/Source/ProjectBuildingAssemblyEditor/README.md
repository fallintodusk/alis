# Building assembly editor module

Owns the portable layout implementation and its native editor realization.

| Surface | Implementation |
|---|---|
| Portable input, kit, plan and refusal | [Plan contract](Public/ProjectBuildingAssemblyPlan.h) and [layout](Private/ProjectBuildingAssemblyPlan.cpp) |
| Native kit reads, realized-output validation and replacement | [Native contract](Public/ProjectBuildingAssemblyRealization.h), [kit admission](Private/ProjectBuildingAssemblyKit.cpp) and [ISM realization](Private/ProjectBuildingAssemblyRealization.cpp) |

Kit admission resolves the accepted ProjectMesh resources. Isolated and persistent
actors save hard mesh references. Persistent callers supply the stable actor
identity and own external actor saves, manifests and rollback.

The planner uses standard C++20 so host checks execute the production algorithm
without loading Unreal. Native MSVC compilation and the isolated scene test
verify the engine adapter separately. No host compiler is runtime authority.
