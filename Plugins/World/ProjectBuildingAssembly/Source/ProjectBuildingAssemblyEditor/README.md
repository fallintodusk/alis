# Building assembly editor module

Owns kit qualification and isolated editor realization.

| Surface | Implementation |
|---|---|
| Shared runtime planner | [Plan contract](../ProjectBuildingAssembly/Public/ProjectBuildingAssemblyPlan.h) and [layout](../ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp) |
| Native kit reads, realized-output validation and replacement | [Native contract](Public/ProjectBuildingAssemblyRealization.h), [kit admission](Private/ProjectBuildingAssemblyKit.cpp) and [ISM realization](Private/ProjectBuildingAssemblyRealization.cpp) |

Kit admission resolves accepted ProjectMesh resources. The isolated preview uses
mesh references directly. World saves the fitted site's soft references and
controls publication through its buildings layer.

The planner uses standard C++20 so host checks execute the production algorithm
without loading Unreal. Native MSVC compilation and the isolated scene test
verify the engine adapter separately. No host compiler is runtime authority.

The rectangular plan exposes the occupied runs along each facade and
story. Each run keeps its original bay numbering so an entrance can reserve a
gap without shifting the window pattern. The direct ISM route expands these
runs into placements. The [native PCG comparison](../../Tests/README.md#native-pcg-facade-comparison)
feeds the same runs to Epic's shape grammar.
