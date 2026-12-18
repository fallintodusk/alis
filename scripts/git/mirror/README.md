# Public Mirror

Utilities in this folder publish a filtered snapshot of the ALIS repository to a separate public mirror repository.

Files:
- [Mirror driver](mirror_to_github.sh) owns release admission, baseline comparison and publication.
- [Windows entrypoint](mirror_to_github.ps1) runs Git Bash with native Git and Python.
- [Snapshot builder](mirror_snapshot.py) selects paths, checks community links and prepares the projected tree.
- [Final validation](validate_mirror.py) checks public files before the driver contacts a remote.
- `mirror_to_github.bat`: simple batch entrypoint for Windows shells.
- `compose_developer_payload.py`: builds the authority-driven binary complement
  for public developers.
- `install_developer_payload.ps1`: verifies and installs that complement into
  a matching ALIS source checkout.
- `refresh_developer_asset_authority.ps1` / `.py`: refreshes every declared
  generated-definition authority from a fresh Unreal Asset Registry inventory,
  or verifies the recorded authority without the editor.
- `mirror.exclude`: blacklist of files and folders removed from the public mirror snapshot.
  A `!pattern` line re-includes paths that an earlier broad rule would remove.
- `sanitize_public_text.py`: anonymizes the filtered snapshot before validation
  and, with `--check`, fails the final tree on any machine-local path. The
  definition of a machine-local path belongs to governance
  (`scripts/ue/check/governance/machine_local_paths.py`); this script applies it.
- `forbidden_text_patterns.regex`: hard-fail content validation for secrets,
  key material, and credential shapes.
- `forbidden_private_text_patterns.regex`: gitignored hard-fail patterns for
  maintainer identities and private values. It is local to the main worktree;
  linked worktrees read that copy. The mirror refuses every mode when it is
  missing or has no active pattern. `mirror-bot` sets commit metadata only, so
  file text depends on this scan.

## Why This Exists

Goal:
- publish source code and public docs to the GitHub branch;
- publish approved generated runtime assets as a separate release payload;
- avoid test outputs, unclassified third-party assets, and local workspace files;
- keep the working repository remotes untouched.

The script does not change local `origin` and does not push from your working repository.

## Public-First Policy

ALIS mirror policy is public-first and denylist-first: a tracked file is
published unless it (or a parent dir) matches a rule in `mirror.exclude`. Folder
name alone does not make content private.
- code is public by default;
- architecture and build docs are public by default;
- build, packaging, and verification scripts are public by default;
- plugin `Data/` JSON schemas and data-driven generator inputs (loot, dialogue,
  UI layouts, vitals) are public references; source in a folder named `Data` is
  code and stays public too.

What stays out of the Git branch:
- secrets and credentials;
- private keys and key material (`*.pem`, `*.key`, `*.p12`, `*.pfx`, `id_rsa*`);
- machine-local config;
- disposable generated outputs;
- licensed or non-redistributable asset payloads;
- UE asset/binary/media file TYPES anywhere - including inside published `Data/`
  dirs, where only text/JSON survives.

Approved persistent generated binaries are not lost. They are selected from
active world authority or an explicit plugin-owned public asset manifest and
published as the separate developer release described below. The Git branch
remains small and cloneable. Unclassified and restricted dependencies remain
outside that release until they are replaced or separately approved.

This matches the long-term direction:
- open-source development;
- public review;
- decentralized distribution and verification;
- no dependence on hidden architecture for security.

If a workflow requires secrets, keep them outside the repository and inject them separately at runtime or in CI.

## Documentation and publication checks

The root README must link to [the security policy](../../../SECURITY.md).
The snapshot builder checks that link and the required community files before
export. [Public source projection](prepare_public_source.py) checks them again
after sanitization. It restores the public project URL in README links that
contain the anonymized GitHub owner and rejects a remaining project placeholder.

The README and onboarding guides decide where to present clone and download
links. The [documentation tests](tests/test_public_source_projection.py)
check local link targets in the public entry documents independently of
projection. Run both checks from the repository root with
`python -m unittest scripts/git/mirror/tests/test_public_source_projection.py`.
Use the [mirror dry run](#make-wrapper) to verify the exported snapshot before
publication.

## Safety Model

The flow is intentionally isolated:
1. Reads tracked paths from the selected commit (HEAD by default).
2. Applies `mirror.exclude` and checks the README link to `SECURITY.md` and required community files before export.
3. Exports selected commit files through a disposable index with automatic
   CRLF conversion disabled and LF as the default. Repository attributes
   still apply. Worktree exports normalize CRLF on paths marked `eol=lf`
   in the disposable copy before validation. Generated projection JSON uses LF
   on every platform.
4. Sanitizes and projects the snapshot, then checks forbidden paths, binary
   content, LFS pointers, forbidden text and machine-local paths. Validation
   records the Git blob ID of each inspected file in temporary storage.
5. Creates a temporary Git repository without machine templates and stages
   the snapshot without global attributes or excludes.
6. Compares every staged path and blob ID with the validated inventory.
   Missing, extra or transformed files stop the run before commit or acceptance.
   A new commit must reference the verified tree before publication.
7. Pushes to `--remote-url` only if `--push` is provided.
8. Deletes temp folder on exit.

This prevents accidental mutation of your working tree and avoids remote misconfiguration in local `.git/config`.

## Baseline Model

The normal mirror flow compares against the mirror remote branch, not against a persistent local clone.

Persistent state:
- the separate mirror repository and its target branch.

Disposable state:
- the temporary mirror repo created for each run.

Normal behavior:
1. fetch the mirror branch tip into the validated snapshot's temporary repository
2. load the baseline into the index without checking out remote files
3. compare the verified tree from `git write-tree` with the baseline tree.

Result:
- an identical tree returns `no-change` and keeps the existing commit;
- no persistent local mirror checkout is required;
- the remote mirror branch is the baseline.

`--ephemeral-preview` is the only mode that runs without a remote baseline. Use it only for one-off local inspection.

## Dirty Working Tree Policy

Default behavior is strict:
- fails if staged files exist;
- fails if unstaged tracked changes exist;
- fails if untracked files exist.

Use `--force` to intentionally publish the current tracked and non-ignored
untracked worktree instead of `HEAD`. This mode requires
`--source-revision HEAD`; it must not be used to label a dirty projection as
another revision. `--allow-dirty` is a backward-compatible alias.

## Usage

Dry run against real mirror baseline:
```bash
bash ./scripts/git/mirror/mirror_to_github.sh --remote-url git@github.com:org/repo.git --dry-run
```

One-off local preview without remote baseline:
```bash
bash ./scripts/git/mirror/mirror_to_github.sh --dry-run --ephemeral-preview
```

Real push:
```bash
bash ./scripts/git/mirror/mirror_to_github.sh --remote-url git@github.com:org/repo.git --push
```

Official ALIS release source uses a protected release branch. The additional
mode rejects any repository except `fallintodusk/alis`, rejects `main` as the
push target, requires the explicit public World manifest projection, and bases
a new release branch on the current remote `main` tip:

```bash
bash ./scripts/git/mirror/mirror_to_github.sh \
  --remote-url git@github.com:fallintodusk/alis.git \
  --branch release/v2.0.0-source \
  --public-world-manifest-root tmp/release/public-world/Manifests \
  --official-release --push
```

Remote execution still requires explicit operator authorization. The flag
validates the destination; it does not grant publication authority.

Windows wrapper:
```powershell
.\scripts\git\mirror\mirror_to_github.ps1 --remote-url git@github.com:org/repo.git --dry-run
.\scripts\git\mirror\mirror_to_github.ps1 --dry-run --ephemeral-preview
.\scripts\git\mirror\mirror_to_github.ps1 --remote-url git@github.com:org/repo.git --push
```

Windows requires Git for Windows and Python 3 on PATH. Native Git resolves
linked worktrees. Only SSH transport uses WSL. The driver reports elapsed
time for each preparation phase and keeps source and mirror indexes separate.

## Developer Project Release

The final release command authenticates the selected public World scopes
and artifacts with `stage_public_world_manifests.py`. The public source
projection uses the same scope contract. It includes enrolled Actor
Placement scopes for the selected public maps. Release preparation then uses
`scripts/ue/editor/level/verify_public_world_maps.py` inside the isolated installed checkout to load the
Kazan and Manhattan maps. These are internal gates; the maintainer entry point
remains `make release X.Y.Z`.

## Generated Definition Authority

After changing generated definitions, use the project Make command:

```powershell
make generate-json
```

It regenerates every registered definition type with orphan cleanup, exports a
fresh Unreal Asset Registry inventory, refreshes every generated-definition
authority declared in `developer_asset_release.json`, and verifies the result.
The scripts remain the implementation owners:

```powershell
.\scripts\git\mirror\refresh_developer_asset_authority.ps1 -Regenerate
```

To refresh manifests from the existing generated assets without regenerating:

```powershell
.\scripts\git\mirror\refresh_developer_asset_authority.ps1
```

The default covers every generated-definition owner. Use `-Owner <name>` for a
targeted manifest refresh or check; it cannot be combined with `-Regenerate`.
Review and commit source, `.uasset`, and manifest changes together. Ordinary
manual composition requires a clean tree.

Check recorded authority without the editor or any writes:

```powershell
make check-generated-json
# direct:
.\scripts\git\mirror\refresh_developer_asset_authority.ps1 -Check
```

Refresh matches the native Unreal class path from Asset Registry to the approved
collection. Refresh, check, and payload composition resolve each source's relative
`$schema` and compare the complete `/Script/Module.Class` registration to that
approval. The publishing owner and the class module are independent. The check also
verifies recorded hashes, package paths, contract metadata, and source-root
completeness. Each generated-definition manifest pins
its owner's release selection and the shared contract schema version. Changing
one owner's selection requires refreshing that owner's manifest. The fresh
editor inventory export proves Asset Registry provenance. The editor-backed
regeneration requires native Windows or WSL with Windows PowerShell/editor
interop; the editor-free check runs natively on WSL.

### Cleanup and identity changes

`make generate-json` runs `GenerateDefinitions -all -cleanup`. Cleanup removes
only generated assets under the generated content path whose `SourceJsonPath` is
absent. It does not delete arbitrary Content assets.

Cleanup runs only after every definition for the type generates cleanly and the
source directory is available. A generation failure or a missing source directory
skips cleanup, so a previously valid generated asset is not deleted.


A same-ID filename-only rename updates the existing asset's recorded source path
in place and preserves its package identity; cleanup keeps it.

An ID change is a manual identity migration, not an ordinary regeneration. The
first `make generate-json` creates the new asset and is expected to stop at the
authority refresh because the previous source-backed asset remains with a stale
source hash. Audit every reference to the previous identity, deliberately
retire the previous generated asset through the editor or a reviewed asset
operation, then rerun `make generate-json` and verify the previous identity is
absent and the new identity is present. Do not rely on cleanup to remove a
source-backed previous asset.

### Fresh inventory

The refresh writes a per-run
`Saved/Inspection/generated_asset_inventory.<run>.json` path through
`ALIS_GENERATED_ASSET_INVENTORY_OUTPUT` and requires that file to exist before
writing any manifest. An editor exit code of 0 without a fresh inventory fails
the workflow rather than reusing an older export.

### Mirror diagnosis

The public projection compares the filtered generated source with the matching
source snapshot: the exact source revision for a clean mirror, the worktree for
`--force`. A source-snapshot mismatch names the stale authority and the refresh
remedy. A filtered copy that differs while the source snapshot matches the
manifest names the sanitizer/projection instead of recommending regeneration.
The strict mirror gate remains; a mismatch fails before push.

Generated surface and pattern recipes need no separate refresh: the owners'
accepted manifests are the authority, and composition rejects a recipe, package, or
recorded dependency that differs from them.

Compose the text-only mirror preview and its matching binary developer payload:

```powershell
.\scripts\git\mirror\mirror_to_github.ps1 `
  --dry-run --ephemeral-preview `
  --developer-release-dir ..\alis-developer-v1 `
  --developer-version 1.0.0
```

The output is one logical archive with a human-readable name. It is either one
file:

```text
ALIS_DeveloperProject_1.0.0_<identity>.zip
```

or, when large, numbered parts:

```text
ALIS_DeveloperProject_1.0.0_<identity>.zip.001
ALIS_DeveloperProject_1.0.0_<identity>.zip.002
```

An archive below the threshold remains a single `.zip`. Larger archives are
split into numbered raw parts, 1900 MiB by default. This stays below GitHub's
2 GiB per-release-asset limit without changing the logical ZIP. The release
also contains its identity manifest, extracted attribution notices, and
`INSTALL_ALIS_DEVELOPER_PROJECT.*`. Applicable ALIS license texts are copied
beside the release so they remain visible before installation.

The composer includes only:

- active manifest-owned production `.uasset` and `.umap` files;
- authored placement levels with first-party provenance, license and package
  hashes in the owning World release selection. Include hashes for every
  package in the selected level's external actor or object namespace;
- selected immutable canonical ZIP bundles;
- persistent generated `.uasset` files selected by
  `developer_asset_release.json` and each plugin-owned authority manifest;
- explicitly selected native producer inputs, authenticated against their
  owning descriptor, package hash and first-party configuration provenance.

Public source JSON, schemas, release contracts, active indexes, and owner
manifests remain in the exact Git tag. The composer reads and authenticates
those owners but does not duplicate their text inside the binary payload.

It rejects TestData, stale generations, HLOD artifacts, incomplete source
collections, untracked files, wrong hashes, and paths outside declared owners.
The isolated official release may admit newly generated, untracked World
packages only when `--allow-dirty` uses an explicit public manifest projection
and each package matches that manifest's SHA-256. Other untracked payload files
remain rejected.
It does not scan every Content folder or guess whether an unrelated third-party
asset is public. A generated definition may retain a soft reference to a
separately obtained dependency; the referenced dependency bytes are not copied.
The dependency gate covers the promised World maps and their required resources.
Producer descriptor inputs become payload only through explicit release selection;
the declaration alone does not grant redistribution rights. The native configuration's
preferred C++ source remains in the matching public source tag.

The payload is composed only after the filtered public candidate commit exists.
Its manifest records the exact full public commit, branch, and intended source
tag. World assets are selected through that candidate's projected public
manifest set, while exact binary bytes come from the isolated committed checkout
after its transactional public World projection.
The internal repository `HEAD` is not used as public source identity.
An ordinary public source-branch advance does not redefine an earlier release:
that payload remains installable from its recorded immutable tag. Only a new
tagged developer release creates a new source/payload pair.

For publication, pass this exact developer directory to the combined release
transaction in `scripts/ue/package/prepare_release.ps1`. The coordinator
re-authenticates the archive parts and rejects extra files before the release
owner approves and signs the complete player/developer release once. Do not
separately sign or add files to the developer payload directory.

Developer install from the exact public source tag recorded by the release:

```powershell
# Run the trusted installer from the clean source checkout.
.\scripts\git\mirror\install_developer_payload.ps1 `
  -ProjectRoot E:\path\to\Alis `
  -ReleaseDir C:\Downloads\ALIS_DeveloperProject_v1 `
  -RequireReleaseSignature
```

The installer requires clean Git source state and exact commit/tag identity, then uses
the trusted source checkout's `verify_release.ps1` to authenticate the download.
It never executes the downloaded installer or verifier. It next verifies every
part, archive, safe path, inventory entry, and existing target before copying.
A conflicting existing payload target aborts the whole install. Public-source
ignore rules keep installed payload files out of Git status, so reinstalling
the same authenticated payload is a verified no-op. The receipt is ignored under
`Saved/DeveloperPayload`.

Composer-local copies of the payload installer are input diagnostics only and
are not published by the combined release. The public bootstrap always
delegates to the trusted installer from the exact source checkout.

The installer restores all currently approved ALIS payloads. It does not make
an unclassified or restricted third-party dependency redistributable. As those
dependencies are replaced by ALIS-generated assets, add their plugin-owned
authority and the same release/install route picks them up.

The combined release places the payload, manifest, notices, and optional
bootstrap in its flat GitHub asset set. Manual exact-tag checkout plus 7-Zip
extraction is the primary Developer path. The optional
`INSTALL_ALIS_DEVELOPER.bat` bootstrap clones the exact public tag and delegates
to this checkout-local installer. It authenticates only the required Developer
assets from the signed checksum manifest; Player archives are not required. Its
default checkout is a sibling of the download directory, and a failed checkout
created by the bootstrap is removed.
The bootstrap is transport orchestration, not a second payload installer or
trust authority.

### Publication boundary

Composition and installation are implemented. Asset publication itself stays
fail-closed: the mirror refuses `--push` when developer release arguments are
present; use `--dry-run` to compose candidates, then sign and upload the
release manually. `mirror --push` does not publish assets.

Routine source pushes are intentionally NOT blocked when generated public
authority (canonical data, public manifests, release selection) changed. The
model is:

- the public source branch is the development tip and advances freely;
- public developers obtain matching binary assets from a tagged developer
  release, whose installer pins the exact recorded commit/tag;
- an advanced source tip therefore never breaks an already published release,
  it only means assets for the newest tip are not installable until the next
  tagged developer release;
- source/asset coherence is enforced at release time by the release flow
  (compose + sign + verify against the exact filtered commit/tag), not by the
  mirror push.

When a push advances authority data past the latest release, the mirror prints
a `[WARN]` so the operator knows a new developer release is eventually due.

### Future direction: continuous asset distribution

Tagged developer releases remain the channel for stable, signed drops tied to
a stable game release. Open research item: a smoother channel that gives
developers the current tip's generated assets without cutting a full release
per commit - candidates include a dedicated asset repository/submodule or a
decentralized distribution channel not subject to GitHub commercial size and
bandwidth restrictions, with the same hash/signature verification model so
developers can fetch and append exactly the data their checkout needs.

Batch wrapper:
```bat
scripts\git\mirror\mirror_to_github.bat --remote-url git@github.com:org/repo.git --dry-run
scripts\git\mirror\mirror_to_github.bat --dry-run --ephemeral-preview
scripts\git\mirror\mirror_to_github.bat --remote-url git@github.com:org/repo.git --push
```

## Make Wrapper

The root `Makefile` exposes two explicit modes. Files under `tmp/release/` never
select a mode implicitly.

Push (default):
```bash
make mirror
```

Bare `make mirror` always invokes the generic `mirror_to_github.ps1` route on
native Windows. Pending release folders do not change its behavior or select a
release publication mode.

Publish the reviewed commit and its explicit release tag:

```bash
make mirror RTAG=v2.0.0
```

`RTAG` is the only switch into reviewed release publication. It is valid only as
`vX.Y.Z` and selects that exact signed workspace. Before contacting the remote,
publication requires full release approval, verifies the signed GitHub
inventory with the release key, and checks that the retained local tag
identifies the commit and tree in the signed release manifest. Publication
preflights the remote tag, publishes the branch and
an absent tag atomically, and reads both identities back. A matching remote
tag already in the branch history makes a retry a no-op, even after the
branch advances. A conflicting tag blocks publication.

Both Make modes use the same mirror remote and WSL SSH configuration.
Set `MIRROR_REMOTE_URL` to select another repository. Set
`MIRROR_GIT_SSH_COMMAND` to override the SSH command in WSL for either mode.
Reviewed publication keeps workspace and signature verification on Windows.
`RTAG` requires native Windows and cannot be combined
with `force` or generic mirror projection arguments. Follow the
[release transaction](../../ue/package/README.md#release-transaction) for signing.

The 2.0.0 release acceptance route uses native Windows PowerShell/Make. The WSL
Make branch remains the generic mirror route and is not evidence for this
release transaction.

Default mirror remote:
```text
git@github.com:fallintodusk/alis.git
```

Dry run:
```bash
make mirror MIRROR_DRY_RUN=1
```

Ephemeral local preview:
```bash
make mirror MIRROR_DRY_RUN=1 MIRROR_EPHEMERAL_PREVIEW=1
```

Publish the current worktree instead of `HEAD`, uncommitted and untracked files
included (see [Dirty Working Tree Policy](#dirty-working-tree-policy)). `force`
is the short spelling of `MIRROR_FORCE=1`:
```bash
make mirror force
make mirror force MIRROR_DRY_RUN=1
```

Compose the matching developer release:

```bash
make mirror MIRROR_DRY_RUN=1 MIRROR_EPHEMERAL_PREVIEW=1 \
  MIRROR_DEVELOPER_RELEASE_DIR=../alis-developer-v1 \
  MIRROR_DEVELOPER_VERSION=1.0.0
```

Override branch or exclude file:
```bash
make mirror MIRROR_REMOTE_URL=git@github.com:org/repo.git MIRROR_BRANCH=main
make mirror MIRROR_DRY_RUN=1 MIRROR_EXCLUDE_FILE=scripts/git/mirror/mirror.exclude
```

Pass raw extra args:
```bash
make mirror MIRROR_ARGS='--help'
```

## Validation Notes

Blacklist filtering is the first line of defense.

ALIS adds a second line of defense:
- hard-fail if global UE asset extensions survive filtering
  (`uasset`, `umap`, `ubulk`, `uexp`, `uptnl`, `ushaderbytecode`, `utoc`, `ucas`, `pak`);
- hard-fail if forbidden binary/media/key file types survive
  (executables, `png`/`jpg`/`exr`/`blend`/`fbx`/`wav`/`mp4`..., `pem`/`key`/`p12`/`pfx`);
- hard-fail if forbidden paths survive;
- hard-fail if any surviving file contains a pattern from `forbidden_text_patterns.regex` or the private pattern file; file type is no filter, because the binary guard keeps the tree text-only. The private list covers every surviving file and runs even when the public list is empty. Failures report path and line only, never the matched text;
- hard-fail if any surviving file still carries a machine-local path as the
  governance definition describes it; published code is never path-rewritten,
  so it fails here and is fixed at source;
- hard-fail if published text contains disallowed foreign-script blocks checked
  by `validate_text_format.py` (Cyrillic and CJK by default), or if surviving
  paths contain any non-ASCII character;
- hard-fail if a Git LFS pointer file survives;
- hard-fail on any non-empty binary-content file (NUL byte) regardless of
  extension - this is what makes "text data only" true, not just the extension
  denylist, so an unknown-extension binary cannot sneak through.

Because the model is denylist-first, plugin `Data/` dirs are validated by file
TYPE, not by path: JSON/text survives, any binary/asset inside is rejected. This
keeps the low-maintenance blacklist model while still stopping unsafe publication.

In other words:
- ALIS docs/scripts are not excluded just because they describe architecture;
- exclusions target concrete risk categories such as secrets, licensed assets, generated binaries, and local machine state.

Secret hardening rules:
- docs and examples must use placeholders such as `<api-key>`, `<password>`, `<user>`, and `<host>`;
- do not publish credential-shaped env assignments such as `API_KEY=<api-key>`;
- do not publish URLs with embedded credentials such as `postgres://<user>:<password>@<host>/db`;
- keep real secrets only in local env files, CI secret stores, or runtime-injected configuration.

## Anonymity Model

The mirror normalizes obvious personal metadata before commit:
- mirror commits always use `mirror-bot <mirror-bot@localhost>`;
- `.uplugin` creator/support metadata is rewritten to project-safe values;
- in published documentation, maintainer-local repo roots and UE/tool install paths are rewritten to neutral placeholders;
- in published documentation, concrete Windows/WSL home paths are rewritten to generic environment variables (`%USERPROFILE%`, `%LOCALAPPDATA%`, `%TEMP%`, `%WSL_HOME%`, `$HOME`); those variables carry no identity and are never rewritten, so published scripts that use them keep working;
- sibling local repos referenced from docs are rewritten to neutral placeholders as well;
- published code is never path-rewritten; a machine-local path in code fails the final check instead;
- maintainer identities are never rewritten: they are listed only in the private pattern file, so a public file that names one fails validation and is fixed at source.

This is intended to remove maintainer identity leakage and machine-local traces.

What it does not do:
- it does not rewrite project-domain identifiers such as public map, region, or lore names;
- it does not hide the ALIS project brand.

If full world-setting anonymity is required, that is a separate content policy decision and cannot be solved safely by generic mirror sanitization alone.

## Recommended Rollout

Phase 1:
- run manually from a trusted maintainer machine;
- validate dry-run output against the real mirror remote;
- push to a separate GitHub mirror repository.

Phase 2:
- move the same script into Azure pipeline once mirror credentials and ownership are settled.
