# Hardware ray tracing in City17

City17 excludes instanced static meshes from the hardware ray tracing scene. This affects repeated building parts, props and foliage. They still render in the main view, but their contribution to hardware-traced lighting and reflections can change. UE controls inclusion with `r.RayTracing.Geometry.InstancedStaticMeshes`. The engine default is 1. [Project setting](../../Config/DefaultEngine.ini)

The original Shipping incident recorded shader binding table growth from 3,072 to 5,120 geometry segments during movement, followed by a prolonged stall and process loss in exclusive fullscreen. A graphics driver reset was never confirmed.

## Qualifying the engine default

Compare values 0 and 1 in the same packaged build on the same GPU and driver. Enter City17 through the main menu, collect the nearby items, and sprint and jump through streaming cells. Confirm exclusive fullscreen at the swap chain, the active DX12 hardware ray tracing settings, and the player's movement. Record when the geometry segment count increases relative to travel and movement.

Compare GPU time, frame time and peak GPU memory over the same moving interval. Check the game exit code, device-removal diagnostics and Windows display events independently. Keep the override unless the Shipping candidate exercises the original allocation during movement, exits cleanly and meets the frame and memory budgets. Reaching the same segment count before movement leaves the original failure case untested. [Epic ray tracing performance guide](https://dev.epicgames.com/documentation/unreal-engine/ray-tracing-performance-guide-in-unreal-engine)

For Development CSV captures on UE 5.9, add `-csvNoProcessingThread` to both runs. The default CSV worker can fault in allocator cleanup after the game requests exit. Verify capture output and the process return code. Use an ordinary unprofiled exit as a control.

## Lumen quality

Capture consecutive frames at fixed views of foliage, repeated building parts and props with the packaged override in place. Compare indirect lighting, reflections and shadows under identical conditions. If a foliage defect reproduces, test changes to the affected assets first. Evaluate mesh distance fields separately on the software tracing path. Keep any comparison with hardware ray tracing enabled for all instances confined to the packaged experiment above.

The renderer selects Lumen through `r.DynamicGlobalIlluminationMethod`. The project's scalability tiers control diffuse indirect lighting. To check reflection denoising in the running build, query `r.Lumen.Reflections.Temporal`. Changing instanced geometry affects the scene that rays hit. It does not select a denoiser. [Scalability settings](../../Config/DefaultScalability.ini) / [Epic Lumen performance guide](https://dev.epicgames.com/documentation/unreal-engine/lumen-performance-guide-for-unreal-engine)
