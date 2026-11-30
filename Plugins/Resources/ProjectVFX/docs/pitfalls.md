# ProjectVFX pitfalls

## A generated Niagara system can lose its emitter on save

**Symptom.** The system compiles in the Editor commandlet and each passage
completes immediately after cold load.

**Root cause.** Niagara copies the seed's object flags to the embedded emitter.
A transient seed prevents the copied emitter and renderer from being saved.

**Fix.** Create the seed in the transient package with ordinary object flags.

**File.** [Passage Niagara compiler](../Source/ProjectVFXEditor/Private/ProjectAmbientPassageNiagara.cpp).

**Regression.** `Project.VFX.Integration.BirdPassageLifecycle` loads the
saved asset through its authored level and samples its live particles.

## A fast-built bird mesh can be invisible in the CPU Niagara renderer

**Symptom.** A live particle has the expected position, scale, renderer,
and bounds, but its mesh is absent from the player view.

**Isolation.** Compare a direct mesh draw and a stock cube in the same
Niagara renderer. The cube rendered with the bird material, while the
fast-built bird stayed invisible with the cube material. The same bird
geometry rendered after the regular mesh build. This isolates the CPU
case. Diagnose stateless emitters separately.

**Fix.** Use the regular Static Mesh build with a committed LOD
description. Check the actual player view as well as the Niagara particle
readback after loading the saved asset.

**File.** [Bird mesh compiler](../Source/ProjectVFXEditor/Private/ProjectAmbientPassageBirdMesh.cpp).
