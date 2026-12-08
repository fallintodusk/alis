# ProjectVFXSystem

The ambient passage actor reads its assigned passage asset and schedules
world-space Niagara components around the local player. Each configured band
owns one timer and at most one live component. Blocked paths retry on a short
timer. EndPlay clears the timers and components.

[ProjectVFX](../../Resources/ProjectVFX/README.md) compiles the resource.
An authored level places the actor and assigns that resource. Native Niagara
owns movement, animation, rendering, and scalability. The actor and runtime
asset type can load on a cooked target without the Editor compiler.

Under the [resource ownership rule](../../../docs/architecture/principles.md#resource-ownership),
ProjectVFXSystem owns scheduling and cleanup. ProjectVFX owns the reusable passage
or effect, and [ProjectObject](../../Resources/ProjectObject/README.md#design-specific-resources)
owns any concrete creature or emitter definition that selects it. World profiles
own geographic placement.

See [runtime pitfalls](docs/pitfalls.md).
