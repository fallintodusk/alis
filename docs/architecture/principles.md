# Architecture Principles

Repository-wide principles that apply when no narrower component owns the
decision.

## Universal Naming Convention

Reusable first-party modules, types, APIs, and log categories use the
`Project*` prefix. `Alis` is reserved for the game module, content, project
configuration, generated Unreal API macro, and user-facing branding.

The executable validator is
[`validate_no_alis_prefix.py`](../../scripts/ue/check/governance/validate_no_alis_prefix.py).

## Machine-Local Values

A value that differs per machine - the repository checkout, engine and tool
installs, user home and temporary directories - is resolved at runtime and never
written into a tracked file, with one exception: `scripts/config/ue_path.conf`
holds the engine and toolchain roots, and a machine whose layout differs
overrides any of its keys in the gitignored `ue_path.local.conf` (see the
[build workflow](../build/workflow.md)).
Scripts derive the repository root from their own location, resolve the engine
through the `scripts/config/` resolvers, find external tools through `PATH` or
the tool's own install registration, and use environment variables such as
`%TEMP%`, `%LOCALAPPDATA%`, and `$HOME` for operating-system locations.
Documentation, examples, and task files show these values as placeholders such
as `<repo>`.

The only other exceptions are text the project does not author - third-party
trees keep their upstream text - and the `CLAUDE.md` and `CODEX.md` agent
adapter symlinks, whose link targets stay machine-bound by operator decision.
The validator lists each exception with its reason.

[`machine_local_paths.py`](../../scripts/ue/check/governance/machine_local_paths.py)
is the executable definition of a machine-local path. The hardcoded-path job of
[`validate_engine_env.py`](../../scripts/ue/check/governance/validate_engine_env.py)
applies it to every tracked file, and the public mirror applies it to every
published file.

## Component Ownership

- A plugin, module, tool, or domain is a black box with an explicit
  responsibility and non-responsibility.
- Put a fact at the narrowest owner that can keep it true.
- Depend on a public contract, never a neighbor's private implementation.
- Keep an owner's action identity, its public contract identity, and provenance apart. An
  owner may recompute whenever its own inputs or implementation change. A consumer invalidates
  only when an input or public contract it actually consumes changes. Information used only as
  provenance (exact bytes, source digests, compiler fingerprints, release manifests)
  authenticates artifacts for acceptance and release and must not become another owner's
  rebuild key.
- Let code, schemas, configuration, and tests own machine-provable facts.
- Use stable documentation for cross-file semantics, invariants, and rationale.

### Resource Ownership

- Own a resource by its semantic purpose. Publish independently reusable resources
  through the matching [resource library](../../Plugins/Resources/README.md).
  Keep resources specific to a concrete definition with that definition's owner.
  File format, generation method, and the number of placed instances are independent
  of ownership.
- A composition can itself be a shared resource when consumers can use it
  independently of a concrete definition. It references published shared inputs
  and owns inputs specific to that composition.
- Consumers use stable public references to published resources. Promote a private
  asset when its inputs, identity, and lifecycle can be defined independently of
  the original object. Migrate references and accepted manifests together so the
  resource has one authoritative owner and, where generated, one write route.
- Keep authoritative recipes and authored assets with their logical owner. That
  owner controls acceptance of generated outputs and manifests. Compilers execute
  the declared write route. Runtime systems own execution and runtime lifetime.
- A concrete creature, prop, building design, or ambient emitter with an authored
  object identity follows [ProjectObject's definition boundary](../../Plugins/Resources/ProjectObject/README.md#design-specific-resources).
  Its definition can reference a shared sound mix, effect, mesh, or material. A
  territory profile owns the geographic placement and site assignments.
- A runtime actor that hosts a system's playback or generation belongs to that
  system, including when the actor is placed directly in a level.

#### Surface ownership

| What the asset owns | Owner |
|---|---|
| An independently reusable texture, mask, or structural pattern that a shader samples | [ProjectTexture](../../Plugins/Resources/ProjectTexture/README.md#ownership) |
| Shared shader behavior such as tiling, blending, or wetness, plus surface families and presets published through their recipe and manifest | [ProjectMaterial](../../Plugins/Resources/ProjectMaterial/README.md#ownership) |
| A standalone authored finish that binds material behavior to chosen textures and settings, including inputs specific to that finish | [ProjectElement](../../Plugins/Resources/ProjectElement/README.md#ownership) |
| A concrete object's surface assignment, object-specific overrides, and private inputs such as an atlas tied to its geometry or UVs | [ProjectObject](../../Plugins/Resources/ProjectObject/README.md#design-specific-resources) |

A road and a roof can reference the same rough asphalt element. The element owns
the finish and textures specific to it. Each object owns its material slot binding.
A generated asphalt preset in a ProjectMaterial family stays with its recipe and
accepted manifest. The publishing contract determines who owns the asset.

## Native Engine First

ALIS uses stock Unreal Engine for both Launcher and source builds. Use Epic's
engine source, binaries and bundled plugins as supplied. Implement project fixes
through configuration or public Unreal extension points in the ALIS component
that owns the behavior.

Maximum reuse of relevant out-of-box Unreal Engine capabilities is mandatory.
This includes Beta and Experimental plugins, expressions, functions, toolsets,
generation, caching, streaming, and profiling facilities. Their maturity label
alone is not grounds for exclusion.

Before implementing a custom equivalent or extending one to solve a new gap:

1. Inspect the selected installed engine's implementation and current official
   documentation for relevant native capabilities.
2. Test the closest viable native option in a bounded disposable experiment when
   inspection cannot establish suitability. Prefer native live parameter controls
   for tuning over repeated C++ changes and rebuilds.
3. Reuse the suitable native facility inside the existing owning black box.
   Keep project authority, public contracts, dependency locality, and recovery intact.
4. For a suspected defect, first [check which supported behavior fails](../agents/scientific_debugging.md#when-a-test-fails).
   If custom work is necessary, record the concrete unmet requirement, native
   candidates considered, evidence of their limitation, and smallest required
   project extension in the change artifact. A preference for familiar custom code
   or an untested performance claim is insufficient.

This is a feature-selection requirement, not a mandate to enable every plugin.
Experiments do not authorize production adoption or replacement of an accepted
owner. Verify identity, repeatability, lifecycle, recovery, and the affected
consumers before promotion. Quality and performance claims require rendered and
measured evidence; a native cache or streaming API alone proves neither.

Review must flag a custom equivalent without the required native investigation
and gap evidence as PATCH. Introduce a wrapper only when the native boundary
cannot satisfy a demonstrated ALIS requirement; keep it limited to that gap.

## Data and Authority

- Give mutable state one authoritative writer.
- Derived manifests, reports, caches, and views never become parallel writers.
- Validate untrusted data at its owning boundary and fail closed when identity,
  compatibility, or required evidence is unknown.
- Generated output is replaced through its owning transaction, not repaired by
  hand.

## Canonical World Authority

Engine-independent canonical World data owns durable World semantics. Unreal
assets and runtime representations are replaceable generated projections: they
contain no unique authored authority and must be reproducible from authenticated
canonical inputs and declared generation contracts. Authored changes enter the
owning source or canonical overlay, never generated asset state.

## Current-Only Architecture

Architecture documents state supported current behavior. Proposed work belongs
in the task tracker, and general evolution belongs in Git.
ALIS does not retain compatibility layers or migration narration without a
verified current consumer.
