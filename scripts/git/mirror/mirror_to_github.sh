#!/usr/bin/env bash
# ALIS public mirror policy:
# - open-source, public, decentralized flow by default
# - code, docs, and scripts are mirrorable unless they contain concrete secret/licensing risk
# - secrets must stay outside the repository and outside the mirror
set -euo pipefail
RUN_START=$SECONDS

case "$OSTYPE" in
  msys*|cygwin*) PYTHON=python ;;
  *) PYTHON=python3
     if [[ -n "${MIRROR_GIT_SSH_COMMAND:-}" ]]; then
       export GIT_SSH_COMMAND="$MIRROR_GIT_SSH_COMMAND"
     fi ;;
esac

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

REMOTE_URL="${MIRROR_REMOTE_URL:-}"
BRANCH="main"
EXCLUDE_FILE="$SCRIPT_DIR/mirror.exclude"
FORBIDDEN_PATTERNS_FILE="${MIRROR_FORBIDDEN_PATTERNS_FILE:-$SCRIPT_DIR/forbidden_text_patterns.regex}"
PRIVATE_FORBIDDEN_PATTERNS_FILE="$SCRIPT_DIR/forbidden_private_text_patterns.regex"
ALLOW_DIRTY=0
DO_PUSH=0
EPHEMERAL_PREVIEW=0
DEVELOPER_RELEASE_DIR=""
DEVELOPER_VERSION=""
DEVELOPER_PART_SIZE_MIB=1900
SOURCE_REVISION="HEAD"
CANDIDATE_DIR=""
PUBLIC_WORLD_MANIFEST_ROOT=""
DEVELOPER_ASSET_ROOT=""
REPORT_PATH=""
OFFICIAL_RELEASE=0
OFFICIAL_BASE_SHA=""

usage() {
  cat <<'USAGE'
Usage:
  ./scripts/git/mirror/mirror_to_github.sh [options]

Options:
  --remote-url <url>                Target mirror remote URL.
                                    Optional for dry-run, required for --push.
                                    Override via env: MIRROR_REMOTE_URL
  --branch <name>                   Target branch name (default: main).
  --exclude-file <path>             Exclude rules file (default: scripts/git/mirror/mirror.exclude).
  --forbidden-patterns-file <path>  Regex file for hard-fail content validation.
                                    Default: scripts/git/mirror/forbidden_text_patterns.regex
  --push                            Push to remote.
  --dry-run                         Do not push. Compares against remote branch when remote exists.
  --ephemeral-preview               Allow local preview without a remote baseline.
  --developer-release-dir <path>    Compose the public developer payload in this empty directory.
  --developer-version <version>     Human release version used in developer archive names.
  --developer-part-size-mib <int>   Split size in MiB (default and maximum: 1900).
  --source-revision <commit>        Private source commit to filter (default: HEAD).
  --candidate-dir <path>            Preserve the local filtered Git repository here.
  --public-world-manifest-root <path>
                                    Project public World manifests into filtered source.
  --developer-asset-root <path>     Compose payload bytes from this generated project root.
  --report <path>                   Write an accepted machine-readable privacy/projection report.
  --official-release                Require the canonical ALIS GitHub remote, a release branch,
                                    and the accepted public World manifest projection.
  --force                           Project the current tracked/untracked non-ignored worktree.
  --allow-dirty                     Backward-compatible alias for --force.
  -h, --help                        Show this help.

Examples:
  ./scripts/git/mirror/mirror_to_github.sh --remote-url git@github.com:org/repo.git --dry-run
  ./scripts/git/mirror/mirror_to_github.sh --dry-run --ephemeral-preview \
    --developer-release-dir ../alis-developer-1.0.0 --developer-version 1.0.0
  ./scripts/git/mirror/mirror_to_github.sh --dry-run --ephemeral-preview
  ./scripts/git/mirror/mirror_to_github.sh --remote-url git@github.com:org/repo.git --push
USAGE
}

info() {
  printf '[%(%H:%M:%S)T] [INFO] %s\n' -1 "$*"
}

fail() {
  printf '[%(%H:%M:%S)T] [FAIL] %s\n' -1 "$*" >&2
  exit 1
}

warn() {
  printf '[%(%H:%M:%S)T] [WARN] %s\n' -1 "$*" >&2
}

write_report() {
  local report_path="$1"
  local source_revision="$2"
  local source_tree="$3"
  local files_changed="$4"
  local push_result="$5"
  info "Writing privacy report for $push_result"
  mkdir -p "$(dirname -- "$report_path")"
  "$PYTHON" - "$report_path" "$source_revision" "$source_tree" "$BRANCH" \
    "$files_changed" "$push_result" "${REMOTE_URL:-none}" <<'PY'
import json
import sys
from pathlib import Path

path, revision, tree, branch, changed, push, remote = sys.argv[1:]
report = {
    "schema": "alis-public-source-privacy-v1",
    "status": "accepted",
    "source_revision": revision,
    "source_tree": tree,
    "branch": branch,
    "files_changed": int(changed),
    "publication_result": push,
    "remote": remote,
    "issue_count": 0,
}
Path(path).write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8", newline="\n")
PY
}

require_cmd() {
  local cmd="$1"
  if ! command -v "$cmd" >/dev/null 2>&1; then
    fail "Required command not found: $cmd"
  fi
}

# Hooks are disabled by pointing at a UNIQUE, empty, per-invocation directory -
# never at /dev/null. On Windows a native git resolves "/dev/null" RELATIVE to the
# repository (it has no drive letter), so git-lfs creates a literal
# <repo>/dev/null/ directory and installs post-checkout, post-commit, post-merge
# and pre-push into it. Git Bash happens to rewrite the argument to "nul" today,
# which only hides the hazard. See git-lfs issue 6297.
# The directory must be per-invocation: a fixed shared path persists between runs,
# so anything that ever drops a hook there would be executed by every later
# "safe" call - the opposite of the guarantee this makes.
PROJECT_TMP_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)/tmp/git/mirror"
mkdir -p "$PROJECT_TMP_ROOT"
PROJECT_EMPTY_HOOKS="$(mktemp -d "$PROJECT_TMP_ROOT/project-empty-hooks.XXXXXX")"
trap 'rm -rf "$PROJECT_EMPTY_HOOKS" 2>/dev/null || true' EXIT

git_safe() {
  git -c core.fsmonitor=false -c core.hooksPath="$PROJECT_EMPTY_HOOKS" -c core.longpaths=true "$@"
}

compose_developer_payload() {
  local public_revision="$1"
  local compose_args=(
    --repo-root "$DEVELOPER_ASSET_ROOT"
    --output-dir "$DEVELOPER_RELEASE_DIR"
    --release-version "$DEVELOPER_VERSION"
    --public-source-tag "v${DEVELOPER_VERSION#v}"
    --public-source-revision "$public_revision"
    --public-source-branch "$BRANCH"
    --world-manifest-root "$MIRROR_DIR/Plugins/World/ProjectWorldData/Data/Manifests"
    --part-size-mib "$DEVELOPER_PART_SIZE_MIB"
    --owner ProjectWorldData
  )
  if [[ "$DEVELOPER_ASSET_ROOT" != "$REPO_ROOT" || "$ALLOW_DIRTY" -eq 1 ]]; then
    compose_args+=(--allow-dirty)
  fi
  info "Composing developer payload for public revision $public_revision"
  "$PYTHON" "$SCRIPT_DIR/compose_developer_payload.py" "${compose_args[@]}"
}

resolve_file() {
  local input="$1"
  local repo_root="$2"
  if [[ -z "$input" ]]; then
    printf '\n'
    return 0
  fi
  if [[ "$input" = /* || "$input" = [A-Za-z]:[\\/]* ]]; then
    printf '%s\n' "$input"
    return 0
  fi
  if [[ -f "$PWD/$input" ]]; then
    printf '%s\n' "$PWD/$input"
    return 0
  fi
  if [[ -f "$repo_root/$input" ]]; then
    printf '%s\n' "$repo_root/$input"
    return 0
  fi
  printf '%s\n' "$input"
}

while (($# > 0)); do
  case "$1" in
    --remote-url)
      shift
      (($# > 0)) || fail "Missing value for --remote-url"
      REMOTE_URL="$1"
      ;;
    --branch)
      shift
      (($# > 0)) || fail "Missing value for --branch"
      BRANCH="$1"
      ;;
    --exclude-file)
      shift
      (($# > 0)) || fail "Missing value for --exclude-file"
      EXCLUDE_FILE="$1"
      ;;
    --forbidden-patterns-file)
      shift
      (($# > 0)) || fail "Missing value for --forbidden-patterns-file"
      FORBIDDEN_PATTERNS_FILE="$1"
      ;;
    --push)
      DO_PUSH=1
      ;;
    --dry-run)
      DO_PUSH=0
      ;;
    --ephemeral-preview)
      EPHEMERAL_PREVIEW=1
      ;;
    --developer-release-dir)
      shift
      (($# > 0)) || fail "Missing value for --developer-release-dir"
      DEVELOPER_RELEASE_DIR="$1"
      ;;
    --developer-version)
      shift
      (($# > 0)) || fail "Missing value for --developer-version"
      DEVELOPER_VERSION="$1"
      ;;
    --developer-part-size-mib)
      shift
      (($# > 0)) || fail "Missing value for --developer-part-size-mib"
      DEVELOPER_PART_SIZE_MIB="$1"
      ;;
    --source-revision)
      shift
      (($# > 0)) || fail "Missing value for --source-revision"
      SOURCE_REVISION="$1"
      ;;
    --candidate-dir)
      shift
      (($# > 0)) || fail "Missing value for --candidate-dir"
      CANDIDATE_DIR="$1"
      ;;
    --public-world-manifest-root)
      shift
      (($# > 0)) || fail "Missing value for --public-world-manifest-root"
      PUBLIC_WORLD_MANIFEST_ROOT="$1"
      ;;
    --developer-asset-root)
      shift
      (($# > 0)) || fail "Missing value for --developer-asset-root"
      DEVELOPER_ASSET_ROOT="$1"
      ;;
    --report)
      shift
      (($# > 0)) || fail "Missing value for --report"
      REPORT_PATH="$1"
      ;;
    --official-release)
      OFFICIAL_RELEASE=1
      ;;
    --allow-dirty)
      ALLOW_DIRTY=1
      ;;
    --force)
      ALLOW_DIRTY=1
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      fail "Unknown argument: $1"
      ;;
  esac
  shift
done

[[ -n "$BRANCH" ]] || fail "Branch cannot be empty"
if [[ "$DO_PUSH" -eq 1 ]] && [[ -z "$REMOTE_URL" ]]; then
  fail "Remote URL is required when --push is used."
fi
if [[ "$DO_PUSH" -eq 0 ]] && [[ -z "$REMOTE_URL" ]] && [[ "$EPHEMERAL_PREVIEW" -eq 0 ]]; then
  fail "Remote URL is required for dry-run baseline comparison. Use --ephemeral-preview only for one-off local preview."
fi
if { [[ -n "$DEVELOPER_RELEASE_DIR" ]] && [[ -z "$DEVELOPER_VERSION" ]]; } ||
   { [[ -z "$DEVELOPER_RELEASE_DIR" ]] && [[ -n "$DEVELOPER_VERSION" ]]; }; then
  fail "--developer-release-dir and --developer-version must be supplied together."
fi
if [[ -n "$DEVELOPER_ASSET_ROOT" ]] && [[ -z "$DEVELOPER_RELEASE_DIR" ]]; then
  fail "--developer-asset-root requires --developer-release-dir."
fi
if [[ "$DO_PUSH" -eq 1 ]] && [[ -n "$DEVELOPER_RELEASE_DIR" ]]; then
  fail "Developer payload publication is not implemented: compose with --dry-run, then use the tracked draft release transaction before pushing source/tag."
fi
if [[ "$DO_PUSH" -eq 1 ]] && [[ -n "$CANDIDATE_DIR" ]]; then
  fail "--candidate-dir is a local evidence output and cannot be combined with --push."
fi
if [[ "$OFFICIAL_RELEASE" -eq 1 ]]; then
  case "$REMOTE_URL" in
    git@github.com:fallintodusk/alis.git|https://github.com/fallintodusk/alis.git|ssh://git@github.com/fallintodusk/alis.git)
      ;;
    *)
      fail "Official release remote must be fallintodusk/alis."
      ;;
  esac
  [[ "$BRANCH" == release/v* ]] || fail "Official release source must use a release/v* branch, not '$BRANCH'."
  [[ -n "$PUBLIC_WORLD_MANIFEST_ROOT" ]] || fail "Official release requires --public-world-manifest-root; private World authority cannot enter the public source or developer payload."
fi
if ! [[ "$DEVELOPER_PART_SIZE_MIB" =~ ^[0-9]+$ ]] || ((DEVELOPER_PART_SIZE_MIB < 1 || DEVELOPER_PART_SIZE_MIB > 1900)); then
  fail "--developer-part-size-mib must be between 1 and 1900."
fi

require_cmd git
require_cmd mktemp
require_cmd date
require_cmd find
require_cmd grep
require_cmd "$PYTHON"

ACTION=dry-run
if [[ "$DO_PUSH" -eq 1 ]]; then ACTION=push; fi
if [[ -z "$REMOTE_URL" ]]; then ACTION=ephemeral-preview; fi
info "Mirror started (mode=$ACTION branch=$BRANCH)"
info "Checking source revision, exclusions and required privacy rules"
REPO_ROOT="$(git_safe -C "$SCRIPT_DIR" rev-parse --show-toplevel 2>/dev/null || true)"
[[ -n "$REPO_ROOT" ]] || fail "Could not detect repository root from script location"
DEVELOPER_ASSET_ROOT="${DEVELOPER_ASSET_ROOT:-$REPO_ROOT}"
if [[ "$ALLOW_DIRTY" -eq 1 ]]; then
  [[ "$(git_safe -C "$REPO_ROOT" rev-parse "$SOURCE_REVISION")" == "$(git_safe -C "$REPO_ROOT" rev-parse HEAD)" ]] ||
    fail "--force projects the current worktree and therefore requires --source-revision HEAD."
fi
SOURCE_REVISION="$(git_safe -C "$REPO_ROOT" rev-parse --verify "$SOURCE_REVISION^{commit}" 2>/dev/null || true)"
[[ -n "$SOURCE_REVISION" ]] || fail "Source revision does not resolve to a commit."
[[ -d "$DEVELOPER_ASSET_ROOT" ]] || fail "Developer asset root does not exist: $DEVELOPER_ASSET_ROOT"
if [[ -n "$PUBLIC_WORLD_MANIFEST_ROOT" ]]; then
  [[ -d "$PUBLIC_WORLD_MANIFEST_ROOT" ]] || fail "Public World manifest root does not exist: $PUBLIC_WORLD_MANIFEST_ROOT"
fi

EXCLUDE_FILE="$(resolve_file "$EXCLUDE_FILE" "$REPO_ROOT")"
[[ -f "$EXCLUDE_FILE" ]] || fail "Exclude file not found: $EXCLUDE_FILE"

if [[ -n "$FORBIDDEN_PATTERNS_FILE" ]]; then
  FORBIDDEN_PATTERNS_FILE="$(resolve_file "$FORBIDDEN_PATTERNS_FILE" "$REPO_ROOT")"
fi
if [[ -n "$FORBIDDEN_PATTERNS_FILE" ]] && [[ ! -f "$FORBIDDEN_PATTERNS_FILE" ]]; then
  fail "Forbidden patterns file not found: $FORBIDDEN_PATTERNS_FILE"
fi

# The private patterns are gitignored, so a linked worktree reads the main worktree's copy.
# Every mode fails closed: a reviewed dry-run candidate is pushed later, outside this script.
if [[ ! -f "$PRIVATE_FORBIDDEN_PATTERNS_FILE" ]]; then
  GIT_COMMON_DIR="$(git_safe -C "$REPO_ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null || true)"
  PRIVATE_FORBIDDEN_PATTERNS_FILE="$(dirname -- "$GIT_COMMON_DIR")/scripts/git/mirror/forbidden_private_text_patterns.regex"
fi
[[ -f "$PRIVATE_FORBIDDEN_PATTERNS_FILE" ]] ||
  fail "Private forbidden patterns file not found: $PRIVATE_FORBIDDEN_PATTERNS_FILE. It is gitignored; restore it in the main worktree."
grep -Eqv '^[[:space:]]*(#|$)' "$PRIVATE_FORBIDDEN_PATTERNS_FILE" ||
  fail "Private forbidden patterns file has no active patterns: $PRIVATE_FORBIDDEN_PATTERNS_FILE"

if [[ "$ALLOW_DIRTY" -eq 0 ]]; then
  info "Checking for staged, unstaged and untracked changes"
  STATUS="$(git_safe -C "$REPO_ROOT" status --porcelain=v1 --untracked-files=all)"
  if [[ -n "$STATUS" ]]; then
    printf '[FAIL] Source repository has local changes:\n%s\n' "$STATUS" >&2
    fail "Commit/stash changes first, or re-run with --force."
  fi
  info "Source is clean. Exporting commit ${SOURCE_REVISION:0:12}"
else
  info "Exporting current worktree including local changes (base ${SOURCE_REVISION:0:12})"
fi

TEMP_ROOT="$(mktemp -d "$PROJECT_TMP_ROOT/repo-mirror.XXXXXX")"
FILTERED_DIR="$TEMP_ROOT/filtered"
MIRROR_DIR="${CANDIDATE_DIR:-$FILTERED_DIR}"

cleanup() {
  local status=$? start=$SECONDS
  info "Removing temporary mirror files"
  rm -rf "$TEMP_ROOT" "$PROJECT_EMPTY_HOOKS" || warn "Could not remove all temporary mirror files"
  info "Cleanup took $((SECONDS - start))s. Total mirror time $((SECONDS - RUN_START))s (exit=$status)"
  return "$status"
}
trap cleanup EXIT

if [[ -n "$CANDIDATE_DIR" ]] && [[ -e "$CANDIDATE_DIR" ]] && [[ -n "$(find "$CANDIDATE_DIR" -mindepth 1 -maxdepth 1 -print -quit 2>/dev/null)" ]]; then
  fail "Candidate directory must be absent or empty: $CANDIDATE_DIR"
fi
mkdir -p "$FILTERED_DIR"
SNAPSHOT_ARGS=("$REPO_ROOT" "$FILTERED_DIR" "$PROJECT_EMPTY_HOOKS" "$EXCLUDE_FILE" "$SOURCE_REVISION")
if [[ "$ALLOW_DIRTY" -eq 1 ]]; then
  SNAPSHOT_ARGS+=(--dirty)
fi
if [[ -n "$PUBLIC_WORLD_MANIFEST_ROOT" ]]; then
  SNAPSHOT_ARGS+=(--world-manifest-root "$PUBLIC_WORLD_MANIFEST_ROOT")
fi
"$PYTHON" -B "$SCRIPT_DIR/mirror_snapshot.py" "${SNAPSHOT_ARGS[@]}"
"$PYTHON" -B "$SCRIPT_DIR/validate_mirror.py" "$FILTERED_DIR" \
  "$PRIVATE_FORBIDDEN_PATTERNS_FILE" "$FORBIDDEN_PATTERNS_FILE" "$TEMP_ROOT/validated.json"

if [[ -n "$CANDIDATE_DIR" ]]; then
  info "Copying the validated tree into the requested candidate directory"
  "$PYTHON" -c 'import shutil, sys; shutil.copytree(*sys.argv[1:], dirs_exist_ok=True)' \
    "$FILTERED_DIR" "$MIRROR_DIR"
fi

START_BASELINE=$SECONDS
info "Preparing temporary mirror repository"
# Do not inherit template info/attributes or info/exclude into the public repository.
git_safe -c init.defaultBranch="$BRANCH" init -q --template= --object-format=sha1 "$MIRROR_DIR"
git_safe -C "$MIRROR_DIR" config gc.auto 0
git_safe -C "$MIRROR_DIR" config core.autocrlf false
git_safe -C "$MIRROR_DIR" config core.eol lf
git_safe -C "$MIRROR_DIR" config core.safecrlf false
git_safe -C "$MIRROR_DIR" config core.longpaths true

if [[ -n "$REMOTE_URL" ]]; then
  git_safe -C "$MIRROR_DIR" remote add mirror "$REMOTE_URL"
  info "Looking up remote branch $BRANCH"
  REMOTE_PROBE_OUTPUT=""
  if REMOTE_PROBE_OUTPUT="$(git_safe -C "$MIRROR_DIR" ls-remote --exit-code --heads mirror "$BRANCH" 2>&1)"; then
    info "Fetching the latest commit on $BRANCH"
    git_safe -C "$MIRROR_DIR" fetch --depth=1 --quiet mirror "$BRANCH"
    git_safe -C "$MIRROR_DIR" update-ref HEAD FETCH_HEAD
  else
    REMOTE_PROBE_STATUS=$?
    if [[ "$REMOTE_PROBE_STATUS" -eq 2 ]]; then
      if [[ "$OFFICIAL_RELEASE" -eq 1 ]]; then
        info "Release branch absent. Fetching main as the parent"
        git_safe -C "$MIRROR_DIR" fetch --depth=1 --quiet mirror main
        OFFICIAL_BASE_SHA="$(git_safe -C "$MIRROR_DIR" rev-parse FETCH_HEAD)"
        git_safe -C "$MIRROR_DIR" update-ref HEAD "$OFFICIAL_BASE_SHA"
      fi
    else
      printf '%s\n' "$REMOTE_PROBE_OUTPUT" >&2
      fail "Cannot establish remote branch state for $BRANCH (git exit $REMOTE_PROBE_STATUS)."
    fi
  fi
else
  info "Running without remote baseline in ephemeral preview mode"
fi

# Seed the index alone so remote files cannot overwrite the validated snapshot.
if BASELINE="$(git_safe -C "$MIRROR_DIR" rev-parse --verify --quiet --short HEAD)"; then
  info "Loading baseline $BASELINE into the temporary index"
  git_safe -C "$MIRROR_DIR" read-tree HEAD
else
  info "No baseline commit. Comparing with an empty tree"
fi
info "Baseline prepared in $((SECONDS - START_BASELINE))s"
START_COMPARE=$SECONDS
info "Indexing the validated snapshot and comparing with the baseline"
: > "$MIRROR_DIR/.git/empty-rules"
GIT_ATTR_NOSYSTEM=1 git_safe -C "$MIRROR_DIR" \
  -c core.attributesFile=.git/empty-rules -c core.excludesFile=.git/empty-rules \
  add -A --verbose | {
  indexed=0
  while IFS= read -r entry; do
    indexed=$((indexed + 1))
    if (( indexed % 1000 == 0 )); then
      info "Git reported $indexed index updates ($((SECONDS - START_COMPARE))s)"
    fi
  done
}
info "Snapshot indexed in $((SECONDS - START_COMPARE))s"
STAGED_TREE="$(git_safe -C "$MIRROR_DIR" write-tree)"
git_safe -C "$MIRROR_DIR" ls-tree -rz "$STAGED_TREE" |
  "$PYTHON" -B "$SCRIPT_DIR/validate_mirror.py" --verify-tree "$TEMP_ROOT/validated.json"
if [[ -n "$BASELINE" ]] && [[ "$STAGED_TREE" == "$(git_safe -C "$MIRROR_DIR" rev-parse HEAD^{tree})" ]]; then
  COMMIT_SHA="$(git_safe -C "$MIRROR_DIR" rev-parse HEAD)"
  if [[ -n "$DEVELOPER_RELEASE_DIR" ]]; then
    compose_developer_payload "$COMMIT_SHA"
  fi
  if [[ -n "$REPORT_PATH" ]]; then
    write_report "$REPORT_PATH" "$COMMIT_SHA" \
      "$STAGED_TREE" 0 "no-change"
  fi
  printf '[SUMMARY] no changes after filtering; nothing to commit\n'
  exit 0
fi

git_safe -C "$MIRROR_DIR" config user.name "mirror-bot"
git_safe -C "$MIRROR_DIR" config user.email "mirror-bot@localhost"

FILES_CHANGED="$(git_safe -C "$MIRROR_DIR" diff --cached --name-only | wc -l | tr -d '[:space:]')"
# Generated public authority (canonical data, public manifests, release
# selection) may advance on the public source branch ahead of the latest
# signed developer release. Public developers obtain matching assets from a
# tagged developer release, whose installer pins the exact recorded
# commit/tag - an advanced source tip does not break installed releases.
# Coherence between source identity and asset payload is enforced by the
# release flow (compose + sign + verify), not by routine mirror pushes.
AUTHORITY_CHANGED=0
while IFS= read -r changed_path; do
  case "$changed_path" in
    Plugins/World/ProjectWorldData/Data/Manifests/*|\
    Plugins/World/ProjectWorldData/Data/Canonical/*|\
    Plugins/*/*/Data/Manifests/public_*.json|\
    scripts/git/mirror/developer_asset_release.json)
      AUTHORITY_CHANGED=1
      break
      ;;
  esac
done < <(git_safe -C "$MIRROR_DIR" diff --cached --name-only)

if [[ "$AUTHORITY_CHANGED" -eq 1 ]]; then
  if [[ "$OFFICIAL_RELEASE" -eq 1 ]]; then
    info "Generated public authority changed relative to the public branch."
    info "The public source tip moves ahead of the latest signed developer release; assets for this tip become installable only with the next tagged developer release."
  else
    warn "Generated public authority changed relative to the public branch."
    warn "The public source tip moves ahead of the latest signed developer release; assets for this tip become installable only with the next tagged developer release."
  fi
fi

info "Creating local mirror commit for $FILES_CHANGED changed paths"
COMMIT_MESSAGE="mirror_$(date -u '+%Y%m%d_%H%M%S_UTC')"

GIT_AUTHOR_NAME="mirror-bot" \
GIT_AUTHOR_EMAIL="mirror-bot@localhost" \
GIT_COMMITTER_NAME="mirror-bot" \
GIT_COMMITTER_EMAIL="mirror-bot@localhost" \
git_safe -C "$MIRROR_DIR" commit -m "$COMMIT_MESSAGE" >/dev/null
COMMIT_SHA="$(git_safe -C "$MIRROR_DIR" rev-parse HEAD)"

[[ "$(git_safe -C "$MIRROR_DIR" rev-parse "$COMMIT_SHA^{tree}")" == "$STAGED_TREE" ]] ||
  fail "Committed mirror tree differs from the verified index."

if [[ -n "$OFFICIAL_BASE_SHA" ]]; then
  [[ "$(git_safe -C "$MIRROR_DIR" rev-parse HEAD^)" == "$OFFICIAL_BASE_SHA" ]] ||
    fail "Official release candidate is not a direct child of remote main."
fi

if [[ -n "$DEVELOPER_VERSION" ]]; then
  git_safe -C "$MIRROR_DIR" tag "v${DEVELOPER_VERSION#v}" "$COMMIT_SHA"
fi

if [[ -n "$DEVELOPER_RELEASE_DIR" ]]; then
  compose_developer_payload "$COMMIT_SHA"
fi

if [[ "$DO_PUSH" -eq 1 ]]; then
  info "Pushing commit to remote branch $BRANCH"
  START_PUSH=$SECONDS
  git_safe -C "$MIRROR_DIR" push mirror "HEAD:$BRANCH"
  info "Remote push finished in $((SECONDS - START_PUSH))s"
  PUSH_RESULT="pushed"
elif [[ -z "$REMOTE_URL" ]]; then
  info "Ephemeral preview complete. No remote baseline or push was used."
  PUSH_RESULT="ephemeral-preview"
else
  info "Dry run complete. Use --push to publish."
  PUSH_RESULT="dry-run"
fi

if [[ -n "$REPORT_PATH" ]]; then
  write_report "$REPORT_PATH" "$COMMIT_SHA" \
    "$STAGED_TREE" "$FILES_CHANGED" "$PUSH_RESULT"
fi

printf '[SUMMARY] branch=%s commit=%s files_changed=%s push=%s\n' \
  "$BRANCH" "$COMMIT_SHA" "$FILES_CHANGED" "$PUSH_RESULT"
