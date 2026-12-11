# Developer Setup Scripts

One-time setup scripts for new developers. Run these after cloning the repository.

---

## Quick Start

```powershell
# After cloning, run from PowerShell:
.\scripts\setup\setup_ue_env.ps1

# Allow the Editor and stable package paths. Windows asks once for UAC consent.
.\scripts\setup\configure_ue_firewall.ps1

# Then from Git Bash:
./scripts/setup/install_hooks.sh
```

---

## Available Scripts

### setup_ue_env.ps1

**Purpose:** Derive machine-local engine state from the repository SOT.

**What it does:**
- Reads UE_PATH from `scripts/config/ue_path.conf` (single source of truth)
- Sets persistent User environment variable in Windows registry
- Updates `.vscode`, local agent settings, and MCP configuration
- Moves only the previously selected engine root; unrelated grants are preserved
- Prepares and validates every file, rolls back partial replacements, then
  updates the environment cache last
- Safe to run multiple times (skips if already set correctly)

**Usage:**
```powershell
.\scripts\setup\setup_ue_env.ps1        # Normal setup
.\scripts\setup\setup_ue_env.ps1 -Force # Override existing value
```

An already-open PowerShell terminal keeps the environment it inherited. To
refresh that terminal from this checkout, run
`.\scripts\setup\setup_ue_env.ps1 -EnvScope Process` directly at its prompt.
Restart the VS Code host for new terminals to inherit the updated user environment.

`make generate` uses UnrealBuildTool to regenerate the Visual Studio solution,
VS Code workspace and IntelliSense databases from the selected engine. Local
VS Code folder settings that reference Unreal's bundled .NET SDK follow the
engine's own SDK selection.

---

### install_hooks.sh

**Purpose:** Install git hooks that automate build cache management.

**What it does:**
- Creates symlinks from `.git/hooks/` to `scripts/git/hooks/`
- Falls back to copying if symlinks unavailable (Windows without Developer Mode)
- Backs up any existing hooks before replacing
- Safe to run multiple times (skips already installed hooks)

**Details:** See [scripts/git/README.md](../git/README.md#installed-hooks) for:
- Installed hooks and triggers
- Why UBT doesn't handle Git natively
- Nuclear option (`ALIS_HOOK_CLEAN_BINARIES=1`)

---

### configure_ue_firewall.ps1

**Purpose:** Prevent repeated Windows Defender Firewall prompts from the UE
Editor and stable packaged Kazan candidate runs.

**What it does:**
- Resolves the launcher engine from `scripts/config/ue_path.conf`
- Adds inbound TCP/UDP Allow rules for the Editor and stable package paths
- Applies Domain and Private profiles by default; Public requires `-IncludePublic`
- Replaces or removes only rules in the `ALIS Unreal Engine` display group
- Reports external Block rules and stops without deleting operator/system policy
- Installs and verifies a replacement generation before removing prior ALIS rules
- Is safe to rerun after an engine or package-path change
- Verifies the installed rules and writes `Saved/Validation/Setup/ue_firewall.json`

Windows Firewall does not support a safe executable-folder wildcard. The script
therefore uses exact durable executable paths instead of granting every program
under the UE or repository directories network access.

**Usage:**
```powershell
# Run from a normal PowerShell. Approve the single UAC prompt.
.\scripts\setup\configure_ue_firewall.ps1

# Explicit opt-in for untrusted Public networks.
.\scripts\setup\configure_ue_firewall.ps1 -IncludePublic

# Remove only rules owned by this setup.
.\scripts\setup\configure_ue_firewall.ps1 -Remove
```

The original terminal remains the reporting surface. A hidden elevated helper uses
an encoded invocation after UAC consent, then the original process independently
verifies the operation receipt and installed count. Child errors return to the
original terminal, and owner scratch is removed. No empty administrator shell is
left open.

Automated packaged gates use `-NoMessaging`, so they never depend on firewall
mutation or operator consent. The rules are for normal interactive Editor and
stable Candidate launches. Windows Firewall has no safe folder wildcard, so a new
stable package location requires rerunning this setup once.

---

## Troubleshooting

**"Permission denied" on Windows:**
```bash
# Run from Git Bash (not CMD/PowerShell)
bash scripts/setup/install_hooks.sh
```

**Symlink fails (Windows without Developer Mode):**
The installer automatically falls back to copying if symlinks are unavailable.
If you see "[OK] Installed (copy)", hooks work but won't auto-update.
Re-run `install_hooks.sh` after pulling hook updates.

To enable symlinks (optional):
```bash
# Enable Developer Mode in Windows Settings
# Settings -> Update & Security -> For developers -> Developer Mode
```

**Windows link primitives (read before creating any link in a script):**

| Primitive | Needs admin? | Notes |
|-----------|--------------|-------|
| `New-Item -ItemType SymbolicLink` (PS 5.1) | YES | Fails with "Administrator privilege required" even when Developer Mode is ON - PS 5.1 does not pass the unprivileged-create flag |
| `New-Item -ItemType Junction` | no | Directory only, same volume, local path. Correct default for a local directory link |
| `os.symlink` (Python) / `ln -s` (Git Bash) | no (Developer Mode) | These DO pass the unprivileged flag, so they succeed where PS 5.1 fails |

Prefer a junction for local directory links, and probe the link by reading
through it - creation can succeed while the link does not resolve.

**[!] Deleting a junction - measured behaviour, not folklore.**

A junction is a reparse point, and detection differs from deletion. Verified on
this workstation (PowerShell 5.1.19041, UE bundled Python 3):

| Operation on a junction | Result |
|-------------------------|--------|
| `os.path.islink()` | returns **False** - a junction is not a symlink |
| `shutil.rmtree()` | **refuses** with `OSError: Cannot call rmtree on a symbolic link` |
| `Remove-Item -Recurse -Force` | removes the link, **target intact** on 5.1.19041 |
| `[System.IO.Directory]::Delete($p, $false)` / `os.rmdir()` | removes the link, target intact - **use this** |

The widely repeated claim that a recursive delete destroys the junction target
did NOT reproduce on the version measured above. No version boundary is
asserted here - only what was observed. Do not depend on it either way: this is
reparse-point handling, not a documented contract, so delete a junction
explicitly with `[System.IO.Directory]::Delete($path, $false)` (or `os.rmdir`)
rather than relying on a recursive delete happening to stop at the link.

The `os.path.islink()` False result is the genuine trap: code that branches on
it will treat a junction as an ordinary directory. Test with the
`ReparsePoint` file attribute instead.

Live example: `.agents/skills` is a junction to `.claude/skills`
(see [link_codex_skills.ps1](../agents/link_codex_skills.ps1)).

**[!] Filename casing: verify the index, not the disk.**

`core.ignorecase` is `true` here because NTFS really is case-insensitive. Git
sets it by probing the filesystem - it DESCRIBES the filesystem and is not a
policy knob. Never set it `false`: that tells git the filesystem distinguishes
`Foo.md` from `foo.md` when it does not, producing phantom duplicate index
entries and checkout collisions.

The consequence to plan for is that a wrong-cased name is invisible locally:

| Command | Reports |
|---------|---------|
| directory listing / `Get-ChildItem` | the on-disk name - matches whatever you expect |
| `git status` | clean, because the two paths compare equal |
| `git ls-files` | **the truth: what is actually recorded** |

So a file committed as `skill.md` while the disk shows `SKILL.md` looks correct
on every Windows check and breaks only for whoever clones onto a case-sensitive
filesystem. Verify casing with `git ls-files`, never with `git status` or a
listing.

Repair with a forced rename, which rewrites the index entry directly instead of
depending on the filesystem to tell the names apart:

```bash
git mv -f path/skill.md path/SKILL.md
```

The resulting staged rename IS the fix. Unstaging it writes the old name back
and `git status` returns to clean, which reads like success - commit it.

**Hook not running:**
```bash
# Check if hook exists and is executable
ls -la .git/hooks/post-merge

# Verify symlink target
readlink .git/hooks/post-merge
# Should show: ../../scripts/git/hooks/post-merge
```

---

## For CI/CD

CI environments typically don't need these hooks (they do clean builds).
Skip hook installation in CI by checking environment:

```bash
if [ -z "$CI" ]; then
    ./scripts/setup/install_hooks.sh
fi
```
