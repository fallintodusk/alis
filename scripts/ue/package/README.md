# Package Scripts

Canonical release packaging entry points for ALIS.

## Release Transaction

The operator uses `make release` and `make mirror` for the GitHub release, then
may publish the same signed game to another authorized channel:

```powershell
make release X.Y.Z RELEASE_SIGN=0
# Review tmp/release/vX.Y.Z/game and tmp/release/vX.Y.Z/github.
make release X.Y.Z
make mirror RTAG=vX.Y.Z
# Manually upload every file from tmp/release/vX.Y.Z/github.
make publish itch
```

`make release` owns the complete local release state machine. From the repository alone it
builds and machine-verifies a stale/missing player Candidate, prepares the
matching filtered public source and developer payload, verifies an isolated
payload install/build and both public maps, composes the combined release, and
resumes the same bytes for signing. It performs no GitHub write.

For a fresh 3.0.0 or later candidate, `make release` pins the clean checkout's
HEAD. Use `SOURCE_COMMIT=<40-digit-commit>` to assert the expected HEAD.
Fresh preparation runs the machine-owned gates and stops at the unsigned
review directory in either signing mode.
Fresh 3.0.0 or later releases check the pinned World Python immediately after
source admission. A host failure stops before candidate validation or input
replacement.
After human review, rerun `make release X.Y.Z` to approve the exact Product,
terms, and rights and sign locally. Full signing checks the retained local Git
tag against the reviewed commit and tree before approval or GPG. It signs and
verifies `game/`, then signs and verifies a staged `github/` projection before
replacing the workspace's unsigned projection. GPG writes and verifies the
checksum and signature in scratch before promotion. On retry, an approved
workspace with an unsigned GitHub projection can regenerate a game checksum
left without its signature. An unmatched signature requires inspection.
Full signing keeps its local inputs available for publication.

Release and reviewed mirror publication share an exclusive workspace lock.
The OS releases its handle when the operation finishes or exits. When a
command reports that the workspace is busy, retry after the active operation
finishes.

Run `make mirror RTAG=vX.Y.Z` after local signing and verification. Upload the
signed assets after that command confirms the public tag. The
[mirror command contract](../../git/mirror/README.md#make-wrapper) owns publication
checks and retries.

Run the Windows handoff regression with
`python -m unittest discover -s scripts/ue/package/tests -p test_reviewed_release_handoff.py`.
It assembles both supported workspace generations and uses a disposable Git remote.

To check a commit while keeping local edits in place, run:

```powershell
make release 3.0.0 RELEASE_SIGN=0 IGNORE_LOCAL_CHANGES=1
```

The flag defaults to `0`. When enabled, the unsigned release runs in a
temporary detached checkout at HEAD or the full SHA specified by
`SOURCE_COMMIT`. Each run retains its logs under
`tmp/release/commit-check/vX.Y.Z/<commit>-<run>/`. A passing run places the
verified unsigned workspace in the `vX.Y.Z/` subdirectory of that run.
The detached release runs the selected commit's coordinator and follows that
revision's policy. Review its warnings in `stdout.log`. The check succeeds when
the coordinator produces a verified unsigned release workspace.

```powershell
powershell.exe -NoProfile -File scripts/ue/package/check_committed_release.ps1 -ReleaseVersion 3.0.0
```
A failed build or release stage prints the error log path and its first
non-empty line when available. The flag leaves `tmp/release/vX.Y.Z/` for
final review, signing, and publication. The checkout is removed at exit.

This path materializes Git LFS assets during checkout and checks their
committed SHA-256 values before launching the release. On Windows, a separate
`git lfs checkout` can leave pointer sizes in Git's index and cause the
release cleanliness check to reject correctly materialized assets.
The detached checkout builds its own Editor for the cook-contract export.
The run directory retains Editor build logs and any failed cook-contract log.
Cleanup follows the release process exit. A shared Zen cache can stay running.

For game-only distribution from an already reviewed unsigned workspace:

```powershell
make release 2.0.0 TARGET=game
make publish itch
```

This path signs and verifies every required platform below `game/`. It does not build, resolve a GitHub
branch or tag, refresh the Player archives, or sign `github/`. The recorded
approval is scoped to game distribution and cannot be promoted into the full
GitHub route from that workspace.

`make publish itch` consumes only an existing signed Windows game projection.
Workspace v1 uses `game/`; workspace v2 uses `game/windows-x86_64/`. By
default it selects the highest stable SemVer workspace directly under
`tmp/release/`; if that selected workspace fails validation, it fails closed
instead of falling back to an older version. `PUBLISH_VERSION=X.Y.Z` selects an
exact version. The Makefile owns the ALIS itch destination;
`ITCH_TARGET=user/game` is an explicit override.

The unsigned mode stops at a hash-verified `pending_owner_approval` directory.
It never approves terms, invokes GPG, or creates signing outputs. A later
`make release 2.0.0 RELEASE_SIGN=0` or `make release 2.0.0` treats a valid
`tmp/release/v2.0.0/` as the candidate authority and reuses those exact files.
Later workspace changes do not rebuild or replace it. To intentionally prepare
a fresh candidate, remove that version directory and run the same unsigned
command; there is no separate rebuild flag.
When the exact default output path still contains a matching pending unsigned
manifest from an obsolete layout, unsigned mode removes it and prepares the
current `game/` plus flat `github/` workspace in the same command.
Signed, partially signed, mismatched, and custom-path legacy state remains
unchanged and fails closed.

Release automation stages the version-scoped inputs under
`tmp/release/inputs/v2.0.0/`:

```text
public-source/
developer/
reports/effective-component-manifest.json
reports/developer-dependency-report.json
reports/public-source-privacy.json
reports/public-world-map-load.json
```

The machine-accepted Windows player Candidate is World-owned until release
preparation has validated the complete workspace. For a multi-platform release,
package/release separately owns the Linux package and Linux platform-acceptance
receipt. Final rendered acceptance requires a native Ubuntu 22.04 x86-64 GPU
host; WSL is limited to transport, filesystem-mode, verifier, and non-rendering
diagnostics. The Linux receipt binds the normalized runtime payload from the
unsigned TAR. Game signing adds only the platform's declared verification
files; final archive refresh must reproduce the accepted runtime payload tree
before the final archive parts are added to the GitHub signing inventory.
Release recoverably adopts both runtime payload trees; interrupted adoption is
resumable and does not leave a second reusable package authority. Human Product
approval belongs to the exact combined release workspace, not an intermediate
package. No agent or maintainer manually populates the input tree.

Signed finalization replaces the GitHub projection through one recognized
workspace-local backup. A retry restores that backup when `github/` is missing,
or removes it only after the replacement `github/` passes workspace and release
manifest verification. Multiple backups fail closed for operator inspection.

`prepare_release.ps1` is the one cross-owner preparation entry point for a
combined player and developer release. It consumes and then adopts the
machine-accepted player Candidate, public source/payload manifests, dependency and
privacy reports, component manifest, attribution, and Product terms. It emits
one versioned workspace under project `tmp/`:

Direct preparation requires an explicit `ReleaseVersion`; its tag is derived as
`v<ReleaseVersion>`. The coordinator passes that same version to preparation.
Missing version input refuses before creating output or adopting the Candidate.

Platform enablement is owned by the
[release platform policy](release_platforms.py), with operational scope in the
[Package and Release Guide](../../../docs/build/packaging_guide.md).
The parked multi-platform format is:

```text
tmp/release/vX.Y.Z/
|-- game/
|   |-- windows-x86_64/   # Directly runnable Windows game.
|   `-- linux-x86_64/     # Directly runnable Linux game.
|-- github/               # Exact flat GitHub Release upload inventory.
|   |-- README.txt
|   |-- ALIS_Win64_vX.Y.Z.zip.001
|   |-- ALIS_Linux_x86_64_vX.Y.Z.tar.001
|   |-- ALIS_DeveloperProject_X.Y.Z_<id>.zip
|   |-- PRODUCT_TERMS.txt
|   |-- INSTALL_ALIS_PLAYER.bat
|   |-- INSTALL_ALIS_DEVELOPER.bat
|   |-- effective-component-manifest.json
|   `-- release_manifest.json
`-- release-workspace.json
```

This shape writes `alis-release-workspace-v2` with
`alis-release-manifest-v4`. Historical 2.0.0 workspace v1 / manifest v3
remains readable and verifiable but is never migrated or reinterpreted in
place. New workspaces use the global policy. Existing workspaces resume their
recorded generation and must pass its manifest, inventory and payload checks.
Semantic version does not select a platform or format.

`README.txt` publishes the version highlights and complete Player/Developer quick
starts, generated by [prepare_release.py](prepare_release.py). For the Windows
guide, edit `release_notes/<version>.json` to change release-specific copy.
The [notes schema](release_notes/release_notes.schema.json) defines the sections.
Versions without a notes file use the Git history entry. Signing refreshes
the Windows archive instructions in the reviewed guide.
The `test_guide_renders_release_notes_json` test uses the latest notes by
default. Set `ALIS_TEST_RELEASE_NOTES` to a version-named JSON file to test
specific copy.
Manual 7-Zip setup is primary for both roles. The BAT/PowerShell pairs
are optional conveniences. Their default installation destinations are siblings
of the download directory, so accepting the prompt leaves the release asset
inventory unchanged. Validation reports stay with the release inputs and are
not public assets. Tagged repository guides and licenses remain in their source
owners instead of being copied into the release.

Player package identity excludes only declared runtime-written state and orders
relative paths by ordinal UTF-8 bytes. The World gate, ProjectCinematic binding,
player archive, and release coordinator must agree byte-for-byte. The focused
cross-owner regression is `scripts/ue/world/test/package_identity.Tests.ps1`.

New release preparation also authenticates both city gameplay, named building
wall/roof rays, native Water visibility and texture cache evidence through
[release Shipping acceptance](release_shipping.py). Both cities must belong to
the final shared Shipping payload/executable and current source state. Referenced
artifacts, including nested Manhattan receipts, are hashed again before output
creation. An accepted machine receipt without a performance review still passes
through this admission boundary. This contract does not alter performance budgets
or authorize reuse of a historical waiver.
An operator wrapper must match its loaded machine receipt's current revision,
source state, Shipping package/executable hashes and operation identity.

```powershell
.\scripts\ue\package\prepare_release.ps1 `
  -ReleaseVersion X.Y.Z `
  -ReleaseDir tmp\release\vX.Y.Z `
  -PublicSourceRoot <exact-public-tag-checkout> `
  -PlayerPackageRoot <accepted-shipping-candidate> `
  -PlayerEvidence <machine-acceptance-composite.json> `
  -DeveloperReleaseDir <developer-payload-directory> `
  -DeveloperPayloadManifest <developer-payload.json> `
  -ComponentManifest <effective-component-manifest.json> `
  -DependencyReport <developer-dependency-report.json> `
  -PrivacyReport <public-source-privacy.json> `
  -MapLoadReport <public-world-map-load.json> `
  -AttributionNotice <developer-payload-directory>\<payload>.notices.json `
  -ProductTerms PRODUCT_TERMS.txt
```

The attribution input is the exact composer-produced notices manifest whose
`payload_id` matches the developer payload. Preparation authenticates every
developer archive part, the joined logical archive, and the complete allowed
developer-directory inventory before copying anything.

The prepared state is intentionally not signable. After reviewing the exact
Product build, Product terms, and rights inputs, the release owner runs
`make release X.Y.Z`. That command boundary records the bounded non-personal
approval through the internal `prepare_release.py approve` transition. There
is no separate confirmation prompt or maintainer command. Only
`ready_for_signature` passes `sign_release.ps1`, and only GPG asks for private
key input. Developers and players run the bundled public verifier; they never
need the private key.

For a tagged public source release, generate
`effective-component-manifest.json` from the clean local candidate tag before signing:

```powershell
python scripts/ue/check/governance/generate_component_manifest.py `
  --tag <tag> `
  --output <release-dir>/effective-component-manifest.json
```

`sign_release.ps1` then includes that root-level manifest in the signed
`SHA256SUMS.txt`.

Focused signing proof:

```powershell
.\scripts\ue\package\tests\test_component_manifest_signing.ps1
```

## Scripts

### `release.ps1`

Coordinates the complete local release state machine over existing owners. It
validates one `X.Y.Z` identity, creates missing owner outputs, prepares or
resumes the exact release directory, keeps unsigned rehearsal private-key-free,
gates approval, invokes the existing signer for `game/` and `github/` in one
finalization pass, and runs the existing consumer verifier against both. It
never writes to a remote.

### `publish_itch.ps1`

Verifies the selected release workspace and its signed `game/` inventory,
then invokes Butler for one exact `user/game:channel`. Workspace v2 always
selects `game/windows-x86_64/`; Linux has no itch publication route. It refuses pending
remote work, downgrade, or changed same-version content; identical
same-version content is an idempotent success. A successful upload is read back
through Butler before the command reports acceptance. Butler owns credentials
outside the repository. This script never builds, signs, mirrors, archives, or
modifies the release workspace.

Focused publisher proof:

```powershell
.\scripts\ue\package\tests\test_publish_itch.ps1
```

### `prepare_release_inputs.ps1`

Internal release step. The release entry point passes the full frozen commit ID
and checks source cleanliness before replacing existing inputs or running the
player and Linux routes.
Preparation creates a detached release-owned worktree at that commit. Developer
definition assets are selected from the release contract's accepted manifests
and checked against their hashes; [release definition assets](release_definition_assets.ps1)
owns that selection. World producer descriptors declare their data inputs.
Before Unreal starts, preparation verifies the exact committed LFS payloads
under `Content/` and `Plugins/`, since the Editor asset registry scans mounted
packages outside the public payload too. It then builds Editor modules in the
checkout. This materialization is local to the disposable release worktree;
the public source and developer payload still use their own allowlists.

It generates public Kazan and Manhattan there from canonical authority and the
declared public profiles using the pinned
[World Python host](../../../tools/World/ExecutionEnvironment/README.md#commands).
These reduced developer profiles omit vegetation and pin developer runtime
profiles that keep environmental time enabled and omit the cosmetic stars.
The sky material and texture lack developer payload approval. Preparation
validates and passes each matching runtime file before the World snapshot. The existing World
snapshot and transaction operate only inside that disposable checkout; the
operator's ProjectWorldData is never their mutation target. No old projection
under `tmp/release` is selected.
It then runs the existing mirror/developer-payload owner, installs the payload
into an isolated exact-tag checkout, builds the Editor, loads Kazan and
Manhattan, runs the dependency audit, and promotes the complete input tree only
after every check passes. The promoted reports record the source commit. Caught
failures remove only their own worktree and verification checkout. An interrupted
projection checkout is recovered on the next run only when its receipt, Git
registration, HEAD, detached state, and dead owner agree; ambiguous or active
paths are left for inspection. Fresh automatic preparation replaces only the
requested version's input tree. Each version retains its own public-source
repository for publication and retry. A custom input destination for fresh
preparation must be absent.
Keep the input tree with the signed full release through mirror publication
and any publication retry.
`-PublicAssetRoot` is an explicit test/diagnostic seam for asset discovery.
Resume/signing uses the already reviewed workspace.
[World pipeline layers](../../../docs/testing/world_pipeline_layers.md) owns
the World and source-to-canonical test route.

### Preparation preflight and failure triage

For fresh automatic release preparation, `RELEASE_CHECKS` accepts comma-separated
`check=mode` entries. Omitted checks use `run`. The selected options apply to a
clean checkout. Detached committed checks use the selected revision's defaults.

| Check | Additional modes |
|---|---|
| `performance` | `off` runs one Development correctness and material-cache route per city without frame-time sampling. The manifest records `not_run`. `reuse` requires a current, fully measured candidate and fails early if none matches. |
| `reinstall` | `off` skips the repeat installation. The initial authenticated clean install is still required. |
| `license`, `dependency`, `map-load`, `public-build` | `off` runs public input diagnostics only. Use `RELEASE_SIGN=0`. Omit both dependency and map-load checks when omitting the public build. |
| `privacy` | `run` is required for public source projection. |

```powershell
make release 3.0.0 'RELEASE_CHECKS=performance=off,reinstall=off'
make release 3.0.0 RELEASE_SIGN=0 'RELEASE_CHECKS=map-load=off'
```

Public diagnostics retain inputs under `tmp/release/diagnostic/` outside the
release workspace. They stop before player validation and assembly. A fresh
release verifies public inputs before building the player candidate. Resume a
reviewed workspace from its recorded evidence. On resume, an explicit performance
mode must match the manifest before the workspace adopts the game.

The local release prints stage starts, outcomes, and durations. Packaged game
waits report elapsed time every 30 seconds and show the live Development log
path. Each attempt appends progress to `tmp/release/logs/vX.Y.Z/<run>/progress.jsonl`
as it runs. The terminal attempt event records total elapsed time and the
outcome, including a successful pause for review or a retained rejected
preview. Informational milestones use `INFO`. Failed stages record a bounded
error message. Public World compiler,
realization, actor-placement, and installed verification failures can retain
redacted evidence and log excerpts with paths relative to the journal. Rollback
uses the original worktree cleanup path.

The detached committed-source check opens its journal before workspace checkout
and LFS materialization. It prints its own wait progress and keeps the child
console output, journal, and retained excerpts under its run directory.

Automatic public-input preparation materializes the committed asset inventory
as one batch. Each explicit required path and the declared definition hashes
are still checked before the isolated Editor build.

Focused preflight overlaps at most two explicitly approved independent
fixtures. Each child keeps its own stdout and stderr logs. Other commands run
serially, and the next batch starts only after the current children finish.

Packaged performance measurement belongs only to explicitly requested release
acceptance. Architectural review and focused preflight use fixtures and report
the remaining release gate without running its benchmark.

Performance budget misses are advisory for release preparation, unsigned
rehearsals, and signing the reviewed workspace. After verifying the manifest,
the release coordinator reports the observed frame p95 and budget once per city
that missed in the console and progress journal. The native receipt keeps its
rejected measurement. The release manifest retains each city's decision,
candidate identity, and receipt hash. Advisory performance requires no separate
operator authorization. Gameplay, streaming, abnormal exits, and incomplete or
invalid evidence still block release. The evidence
contract is owned by [release performance acceptance](release_performance.py).

```powershell
.\scripts\ue\package\run_release_preflight.ps1 -PlanOnly
.\scripts\ue\package\run_release_preflight.ps1
```

The command selects focused checks from changed paths against `-Base` (default
`HEAD`), including staged and untracked source. The shared World collector
resolves the base to one commit and includes both rename endpoints. `-Owner`
adds checks to automatic selection; it cannot remove required coverage. Correct
an overly broad classifier at its owner. The command uses existing fixtures and
delegates a single incremental Editor build and two-city gameplay admission to
the World owner when needed, and checks
syntax and governance. It does not cook, package, regenerate territories,
prepare official release inputs, or require a commit. Review its plan before
an expensive runtime probe. [World release impact routing](../world/README.md#release-impact-routing)
owns profile/schema validation and World consumer selection. The plan and receipt
record the resolved base, changed paths, and unexecuted World gate requirements.
A focused preflight PASS does not certify those Matrix or promotion requirements.

Before a frozen release run, inspect the focused evidence for each changed
preparation owner. Run only missing or invalidated checks in the current
checkout. After a failure, read the first failed stage and use its row:

| Owner/stage | Focused check before release | Failure evidence |
|---|---|---|
| Product gameplay, movement, collision and streaming | [Uncooked World gameplay admission](../world/README.md#uncooked-gameplay-admission) and directly affected policy/receipt fixtures | First native product or traversal error; source/module identity and no-mutation receipt |
| World profiles and schemas | [World release impact routing](../world/README.md#release-impact-routing) | Inline-schema or affected-consumer validation failure; World plan requirements |
| Committed inputs and World projection | `test_public_world_projection.ps1` and `test_isolated_source_workspace.ps1` under `scripts/ue/package/tests/` | Attempt journal, retained compiler or realizer excerpts, and isolated LFS/build console output |
| Public manifest and source selection | `test_stage_public_world_manifests.py` and `test_public_source_projection.py` under `scripts/git/mirror/tests/` | Manifest hash or public-source privacy report |
| Native Windows mirror and WSL SSH handoff | `test_mirror_linked_worktree.ps1` under `scripts/git/mirror/tests/`; source-only dry run when the adapter changes | Mirror report and Git handoff error |
| Developer payload, installation, and dependency rules | `test_developer_payload.py` and `test_developer_dependency_audit.py` under `scripts/git/mirror/tests/` | Projected manifest SHA-256, installer output, or rejected package/code/reason in the retained release log |
| Release entrypoint and workspace assembly | `test_release_entrypoint.ps1`, `test_prepare_release.py`, and `test_prepare_release_v4.py` under `scripts/ue/package/tests/` | First failed release stage and its log |
| Assembled public Editor build and map loads | Public Editor build and `scripts/ue/editor/level/verify_public_world_maps.py` in a clean installed scratch checkout | Build output and `reports/public-world-map-load.json` |

The focused fixtures prove their individual boundaries. A real installed public
checkout must build and load both generated maps; fixtures cannot establish that.

#### Triage a packaged performance miss

When investigating a measured budget miss, preserve the receipt and playable
build and report the affected city, measured p95, and budget. Authenticate the retained
payload and use at most one comparable replay, counting evidence already
available. Match the route, settings, effective clock mode, and host conditions.
Before/after CPU and GPU samples describe those windows. Use in-run samples
when attributing a slowdown to host load.

If the replay passes or the comparison is inconclusive, record the result and
hand the build back for operator review. Profile a focused section only when
the slowdown repeats under comparable conditions or the operator supplies a
specific player repro. State which decision the capture can change before
running it. Preserve the measured verdict in the release evidence. Correctness
or evidence failures follow their own triage.

Before requesting a frozen commit after a late failure, explicitly authorized
diagnostic continuation may exercise every remaining unsigned stage using the
current working-tree correction and existing lower-level owners. Reuse only
authenticated unchanged inputs allowed by the impact table below. Keep the old
player package and receipt bound to their original source identity; assembly
accepts that identity as an explicit private-source input alongside the current
public projection. If a diagnostic projection changes the full package tree,
record its derived identity separately from the immutable original receipt and
authenticate the unchanged runtime bytes. Keep all outputs and the ledger under
`tmp/release/diagnostic/`, labelled non-authoritative. Do not recook or regenerate
World inputs merely to continue a downstream payload or assembly diagnosis.
Exercise installation, reinstall, dependency closure, clean public build, map
loads and unsigned workspace verification before stopping for the operator
commit. These results never satisfy frozen release acceptance.

Run the release dependency audit on the assembled public checkout after the
developer payload is installed. A private checkout can still resolve references
that the public projection deliberately changes or removes. For a local fix,
inspect the selected owner's native closure and use the installed public audit
for release acceptance. The dependency audit gathers the native Asset Registry
before walking references and prints rejected packages before input cleanup.

Use the focused check for the first failed boundary in the current checkout or
a small fixture. Keep valid earlier receipts; do not create a new full release
worktree or replay both cities for each mirror, payload, or installer fix. A
failed automatic preparation is not stage-resumable after rollback, so its
intermediate files are diagnostic, not release authority. Diagnostic continuation
composes explicit inputs; it does not resume or promote the failed automatic run.
When the diagnostic tail is green and the candidate is committed, run the
complete unsigned release from that frozen source
revision. Outside an explicit package request or release preparation, do not
start a package build; [World test layers](../../../docs/testing/world_pipeline_layers.md)
owns the gate choice.

For each fix, record the first failed owner/property, cheapest permanent
reproducer, invalidated outputs, and reusable evidence in the current task.
Use this impact table for debugging; it does not change frozen-source authority:

| Changed input | Focused rerun | Candidate bytes/evidence invalidated |
|---|---|---|
| Shared game runtime executable | Native policy and two-city uncooked gameplay | Game executable and both packaged runtime proofs; public consumer closure only when affected |
| One city's harness/receipt wrapper | Its fixture and affected runtime proof when invocation behavior changed | That wrapper's evidence; unchanged game/content bytes remain diagnostic inputs |
| Shared performance evidence parser | Aggregate/envelope fixtures and affected evidence parsing | Parser/aggregate proof, not unchanged package bytes |
| Projection, mirror or developer payload composer | Its projection/worktree/manifest/payload fixtures | Its downstream public/payload outputs, not private game correctness |
| Generated content or runtime profile | Affected producer/authority checks and gameplay consumers | Actual changed cook inputs and their consumer proofs |
| Release docs/todo | Links, ASCII and diff checks | No runtime or package acceptance property |

The full source-state digest authenticates the frozen checkout, not just game
code. A failed preparation rolls back and is not stage-resumable. Retained
bytes/receipts can reproduce a local defect but cannot be relabelled as another
frozen candidate. Once the corrected candidate is committed, the final release
route still binds its exact source and promotes the same artifact bytes through
its downstream gates.

### `package_release.ps1`

Packages a Win64 or Linux x86-64 release build through `RunUAT BuildCookRun`.

Defaults:

- reads `UE_PATH` from `scripts/config/ue_path.conf`
- for Linux, reads the exact side-by-side `LINUX_MULTIARCH_ROOT` from the same
  config owner, checks it against the selected engine's `Linux_SDK.json`,
  scopes it to UAT, and restores the caller environment
- binds the package to one unchanged source revision and effective source-state
  digest in `package_summary.txt`
- uses `Shipping`
- uses `-nodebuginfo` so staged `.pdb` files do not bloat the distributable package
- uses `-skipencryption` for public release packaging
- disables Asset Registry cache reads for the cook so replaced World Partition
  external actors are discovered from the current content tree
- uses `1900 MiB` split threshold for GitHub-safe archive transport
- writes a `package_summary.txt` into the output directory
- on Win64, exports the expected ObjectDefinitions from the selected engine's
  project editor after BuildCookRun. The IoStore comparison uses that inventory
  and keeps it with the receipts and listing logs under `tmp/package/iostore/`
- accepts `-RequiredCookMap` for validation runs; this preserves the configured
  `MapsToCook` set and adds one explicit map without editing shipping config

### `inspect_iostore.ps1`

Lists every packaged IoStore container through the configured engine's
`UnrealPak`, proves one exact required package entry, and writes a structured
receipt with the largest listed entries. It does not infer payload presence
from Asset Registry text or a cook configuration mention. It rejects any
`ProjectWorldTestData` entry. Listed ProjectWorld production bytes are
observability, not a dependency-closure or without-world delta.

Examples:

```powershell
.\scripts\ue\package\package_release.ps1 `
  -OutputDir Saved\PackageRelease\Candidate `
  -RequiredCookMap /ProjectWorldData/Generated/Territory/L_ProjectWorldKazanTerritory
```

```bat
scripts\ue\package\package_release_source.bat -CreateReleaseArchive -SplitSizeMB 1900
```

The default command resolves the installed launcher engine and is the fast
candidate/package-iteration route. The source wrapper is the explicit public
release route. A non-installed engine is rejected unless that wrapper supplies
`-SourceRelease`, because source UAT also schedules editor and cook-tool targets
and may require a large one-time toolchain rebuild.

Do not alternate launcher and source roots for ordinary iteration. UBT stores
absolute engine paths in project target metadata and response files under the
shared project `Intermediate/` and `Binaries/` trees. Changing roots invalidates
that metadata in both directions. Source Shipping also enables logging through
a unique build environment, so a cold public-release gate can legitimately
compile engine code; that cost does not belong in Kazan candidate iteration.

Focused admission regression:

```powershell
.\scripts\ue\package\tests\test_engine_route_admission.ps1
```

Key parameters:

- `-Platform` selects `Win64` or `Linux`
- `-EngineRoot` optional engine override without changing `scripts/config/ue_path.conf`
- `-SourceRelease` explicit admission for a non-installed source engine; the
  public source wrapper supplies it
- `-OutputDir` explicit archive directory
- `-RequiredCookMap` extends the configured release map set for an exact
  profile-owned package proof. Omit it for normal releases. Development also
  supports `/Game/Project/Maps/Test/` for the [two-process character check](../../../docs/testing/character_parity.md#separate-packaged-players).
  The inspector requires one matching map entry in the cooked containers.
- `-SkipBuild` skips the build step but still cooks/packages
- `-IncludeStagedDebugFiles` keeps `.pdb` files in the packaged output
- `-EncryptContent` opt-in override for encrypted containers
- `-CreateReleaseArchive` creates a Windows zip, optionally split into parts;
  Linux transport is TAR-owned by `release_platforms.py` so executable modes
  survive
- when a created zip already fits under the requested split threshold, the script keeps a normal `.zip`
- `-SplitSizeMB` archive split size in MiB, default `1900`

### `package_release.bat`

Windows wrapper for `package_release.ps1`.

The packager fails closed unless every file under the UAT staged Windows tree
exists in the archive with the same size. This guards against UAT reporting a
successful archive after copy retries were exhausted. For an exact L0 check of
this verifier without cooking or packaging, run:

```powershell
python -m unittest scripts/ue/package/tests/test_verify_staged_archive.py
```

Example:

```bat
scripts\ue\package\package_release.bat -OutputDir Saved\PackageRelease\Candidate
```

### `sign_release.ps1`

Generates a signed checksum manifest for one release projection.

Defaults:

- discovers `gpg.exe` from PATH or common Windows install locations
- rejects the directory before key access unless `release_manifest.json` is
  hash-clean and `ready_for_signature`
- reuses the ALIS site trust fingerprint `3B9885F0C2D8D927C27FAB58F61A530034CFB5E7`
- `GitHub` mode signs every prepared flat release asset
- `Game` mode signs one coordinator-selected recursive runnable tree with safe
  relative paths; workspace v2 requires an exact closed platform key and the
  release coordinator signs both platform children in one approval pass
- Windows game verification is `VERIFY_ALIS.bat` plus PowerShell under
  `Verification/`; Linux game verification is `VERIFY_ALIS.sh`; both bind the
  same ALIS public key and detached-signature authority
- exports the public half of the selected signing key as `ALIS_PUBLIC_KEY.asc`
- includes the exported key in `SHA256SUMS.txt` so every distribution mirror carries the same key asset
- excludes `SHA256SUMS.txt` and `SHA256SUMS.txt.asc` from the manifest; the signature signs the manifest, and the manifest never hashes itself
- preserves the already-reviewed `README.txt` unchanged
- copies the Windows and Linux GitHub verifiers into the flat release directory
  before hashing so advanced users have a self-contained verifier next to the
  archives
- requires unique public filenames only for the flat GitHub projection
- verifies the detached signature after signing
- writes a summary only when an explicit path outside the upload directory is
  requested

This is an internal worker of signed `make release X.Y.Z`, not a separate
operator step.

Key parameters:

- `-ReleaseDir` projection root; Game mode accepts only the workspace's exact
  v1 `game/` child or selected v2 platform child
- `-Projection` selects `GitHub` or `Game`; release coordination owns this choice
- `-ApprovalDir` points Game mode at the same workspace's exact `github/` child
- `-GamePlatform` is coordinator-owned and required only for workspace v2
- `-GpgPath` optional explicit path to `gpg.exe`
- `-GpgHome` optional explicit signing keyring directory; it is mandatory when `-SigningKeyFingerprint` differs from the canonical ALIS key
- an explicit GPG home must already exist, must be owned by the calling operation, and is rejected if it resolves to the default user GPG directory or user profile
- the signing script never deletes an explicit GPG home because it contains caller-owned secret-key material; a throwaway test harness must clean only the disposable home it created
- `-SigningKeyFingerprint` override only if the ALIS public trust identity changes
- `-SummaryPath` optional signing receipt outside the upload directory
- `-SkipVerify` skips the post-sign `gpg --verify` step

### `sign_release.bat`

Windows wrapper for internal diagnostics around `sign_release.ps1`.

### `verify_release.ps1`

Verifies a signed checksum manifest and its listed files using the ALIS public
key bundled with the selected projection.

Defaults:

- uses explicit `-PublicKeyPath` first, then bundled `ALIS_PUBLIC_KEY.asc`
- falls back to `https://fall.is/assets/security/public-key.asc` only for older releases without a bundled key
- requires exactly one primary key in the verification keyring and pins it to
  fingerprint `3B9885F0C2D8D927C27FAB58F61A530034CFB5E7` by default
- accepts signing subkeys that GPG validates under that primary key
- passes a temporary GPG home explicitly to all public-key operations, so it does not initialize or modify the user's main keyring
- verifies both the detached signature and every asset hash listed in
  `SHA256SUMS.txt` by default
- accepts an explicit required-asset subset for role installers without
  requiring unrelated downloads
- writes a summary only when an explicit path outside the download directory is
  requested
- when copied into a release directory, it can infer that directory automatically without `-ReleaseDir`

Examples:

```powershell
.\scripts\ue\package\verify_release.ps1 `
  -ReleaseDir tmp\release\v2.0.0\github
```

```powershell
.\scripts\ue\package\verify_release.ps1 `
  -ReleaseDir <release-dir> `
  -PublicKeyPath <site-repo>\assets\security\public-key.asc `
  -GpgPath "C:\Program Files\Git\usr\bin\gpg.exe"
```

Key parameters:

- `-ReleaseDir` packaged release output directory that contains archive parts and the hash/signature files
- `-PublicKeyPath` optional local ALIS public key file
- `-BundledPublicKeyName` override only for a legacy/nonstandard release asset name
- `-ManifestRelativePath` and `-SignatureRelativePath` locate a projection's
  signed envelope under its root
- `-AllowRelativeAssetPaths` enables recursive game-manifest entries
- `-RequireExactInventory` rejects unsigned extra files in a game projection
- `-PublicKeyUrl` override only if the site public key URL changes
- `-ExpectedFingerprint` override only if the ALIS trust identity changes
- `-TempGpgHome` optional explicit temporary verification keyring directory
- `-RequiredAsset` verifies only named downloaded assets after authenticating
  the complete checksum manifest
- `-SummaryPath` optional verification receipt outside the download directory
- `-KeepTempKeyring` keeps the temporary verification keyring for debugging

### `verify_release.bat`

Windows wrapper for `verify_release.ps1`.

Example:

```bat
scripts\ue\package\verify_release.bat -ReleaseDir <release-dir>
```

### `verify_release.sh`

Linux-native consumer verification for the flat GitHub asset set and the
signed Linux game tree. It checks the canonical ALIS key fingerprint, detached
signature, every SHA-256 entry, and exact inventory without PowerShell. It
applies the same single-primary-key policy as the PowerShell verifier.

Linux release eligibility requires copying the GitHub-shaped TAR parts to the
native Ubuntu acceptance host's local Linux filesystem before verification,
extraction, executable-mode checks, and execution of the exact launcher. Shared
storage and `/mnt/*`-style mounts are transport only and cannot provide the
runtime-filesystem evidence. The existing WSL route remains a bounded
diagnostic and cannot issue the final rendered acceptance receipt.

## Notes

- For the current ALIS target, source-engine packaging is the verified path.
- source Shipping enables logging with a unique build environment and is a
  deliberate cold public-release gate, not a daily iteration path
- Public release packaging defaults to `-skipencryption`; encrypted startup
  containers currently fail with `Failed to find requested encryption key
  00000000000000000000000000000000`.
- Current ALIS zip headroom under GitHub's 2 GiB limit is only about `256 MiB`, so split archives are the default safe GitHub transport path.
- Each newly signed release is locally verifiable from its mirrored files. The site trust page remains the authoritative out-of-band fingerprint confirmation.
- Normal users do not need to run `verify_release.ps1`; it exists for advanced authenticity checks.
- For Windows advanced users, the preferred release-side entry point is `VERIFY_RELEASE.bat` inside the packaged release folder.
