# ProjectVFXSystem

The ambient passage actor reads its assigned passage asset and schedules
world-space Niagara components around the local player. Each configured band
owns one timer and at most one live component. Blocked paths retry on a short
timer. EndPlay clears the timers and components.

[ProjectVFX](../../Resources/ProjectVFX/README.md) compiles the resource.
An authored level places the actor and assigns that resource. Native Niagara
owns movement, animation, rendering, and scalability. The actor and runtime
asset type can load on a cooked target without the Editor compiler.

See [runtime pitfalls](docs/pitfalls.md).
