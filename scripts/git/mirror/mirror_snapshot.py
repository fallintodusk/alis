"""Build the public snapshot from a pinned Git tree or the requested worktree."""

import argparse
import os
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from fnmatch import fnmatchcase
from pathlib import Path

import prepare_public_source as projection
from sanitize_public_text import sanitize_tree


def log(message, level="INFO"):
    print(f"[{time.strftime('%H:%M:%S')}] [{level}] {message}", flush=True)


@contextmanager
def phase(name):
    start = time.monotonic()
    log(name)
    try:
        yield
    except Exception:
        log(f"{name} stopped after {time.monotonic() - start:.2f}s", "FAIL")
        raise
    log(f"{name} ({time.monotonic() - start:.2f}s)", "OK")


def progress(name, results, total, start=None):
    """Count returned work, never queued futures."""
    if start is None:
        start = time.monotonic()
    last = start
    milestone = 25
    for done, result in enumerate(results, 1):
        yield result
        percent = done * 100 // total
        now = time.monotonic()
        if done == total or (total >= 128 and percent >= milestone) or now - last >= 3:
            log(f"{name} {done:,}/{total:,} ({percent}%, {now - start:.1f}s)", "PROGRESS")
            last = now
            milestone = (percent // 25 + 1) * 25


def read_rules(path):
    excluded, kept = [], []
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        keep = line.startswith("!")
        line = (line[1:] if keep else line).replace("\\", "/")
        (kept if keep else excluded).append(line + "**" if line.endswith("/") else line)
    return excluded, kept


def mirror_excluded(path, rules):
    excluded, kept = rules
    return any(fnmatchcase(path, rule) for rule in excluded) and not any(
        fnmatchcase(path, rule) for rule in kept
    )


def worktree_file(root, name):
    path = root / name
    try:
        path.lstat()
    except FileNotFoundError:
        return False
    if path.is_symlink() or not path.is_file() or path.resolve() != path.absolute():
        raise ValueError(f"Expected a regular worktree file: {name}")
    return True


def build(args):
    source = args.source.resolve()
    target = args.target.resolve()
    git = ["git", "-c", "core.fsmonitor=false", "-c", f"core.hooksPath={args.hooks.resolve()}",
           "-c", "core.longpaths=true", "-C", str(source)]
    with phase("Select public paths and check community links"):
        rules = read_rules(args.exclude)
        listing = (["ls-files", "-z", "--cached", "--others", "--exclude-standard"]
                   if args.dirty else ["ls-tree", "-rz", args.revision])
        paths = {}
        records = subprocess.check_output(git + listing).rstrip(b"\0").split(b"\0")
        for record in progress("Filter paths", records, len(records)):
            if not record:
                continue
            if args.dirty:
                raw = record
            else:
                meta, raw = record.split(b"\t", 1)
            name = raw.decode("utf-8")
            if mirror_excluded(name.replace("\\", "/"), rules):
                continue
            if "\\" in name or ".git" in name.lower().split("/"):
                raise ValueError(f"Unsafe mirror path: {name}")
            if args.dirty:
                if not worktree_file(source, name):
                    continue
            elif not meta.startswith((b"100644 ", b"100755 ")):
                raise ValueError(f"Expected a regular Git blob: {name}")
            paths[name] = raw
        if "README.md" not in paths:
            raise ValueError("Missing public README.md")
        readme = ((source / "README.md").read_bytes() if args.dirty else
                  subprocess.check_output(git + ["show", args.revision + ":README.md"]))
        projection.verify_community(readme.decode("utf-8-sig"), paths.__contains__)
        log(f"Selected {len(paths):,} files, skipped {len(records) - len(paths):,} paths. "
            "README security link and community files verified.")

    with phase("Export public snapshot"):
        empty_attributes = target.parent / "empty.attributes"
        empty_attributes.touch(exist_ok=False)
        env = dict(os.environ, GIT_ATTR_NOSYSTEM="1")
        git.extend(["-c", "core.autocrlf=false", "-c", "core.eol=lf",
                    "-c", f"core.attributesFile={empty_attributes}"])
        selected = b"\0".join(paths.values()) + b"\0"
        if args.dirty:
            log("Copy worktree files with 8 threads and apply repository LF rules")
            attrs = subprocess.check_output(git + ["check-attr", "-z", "--stdin", "eol"],
                                            input=selected, env=env).split(b"\0")
            lf_paths = {name.decode("utf-8") for name, _, value in
                        zip(attrs[0:-1:3], attrs[1::3], attrs[2::3], strict=True) if value == b"lf"}

            def copy(name):
                dest = target / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                if name in lf_paths:
                    dest.write_bytes((source / name).read_bytes().replace(b"\r\n", b"\n"))
                    shutil.copymode(source / name, dest)
                else:
                    shutil.copy2(source / name, dest)

            with ThreadPoolExecutor(max_workers=8) as pool:
                list(progress("Copy files", pool.map(copy, paths), len(paths)))
        else:
            log(f"Check out {len(paths):,} files from a temporary index with up to 4 workers")
            env["GIT_INDEX_FILE"] = str(target.parent / "head.index")
            subprocess.run(git + ["read-tree", args.revision], check=True, env=env)
            subprocess.run(git + ["-c", "checkout.workers=4", "checkout-index", "-q", "-z",
                                  "--stdin", f"--prefix={target.as_posix()}/"],
                           input=selected, check=True, env=env)

    with phase("Sanitize public text"):
        rewritten = sanitize_tree(target, progress)
        log(f"Rewrote {rewritten:,} files for public distribution")
    with phase("Project and verify public configuration"):
        log("Apply plugin, README, config and generated asset rules")
        if args.world_manifest_root:
            log("Replace world manifests with the supplied public set")
        projection.project(target, args.world_manifest_root, source,
                           None if args.dirty else args.revision)
        log("Remove Git LFS filters from snapshot attributes")
        neutralize_lfs_attributes(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("source", "target", "hooks", "exclude"):
        parser.add_argument(name, type=Path)
    parser.add_argument("revision")
    parser.add_argument("--dirty", action="store_true")
    parser.add_argument("--world-manifest-root", type=Path)
    try:
        build(parser.parse_args())
    except (OSError, ValueError, KeyError, projection.ProjectionError,
            subprocess.CalledProcessError) as error:
        print(f"[FAIL] {error}", file=sys.stderr)
        return 1
    return 0


def neutralize_lfs_attributes(root):
    lfs_tokens = {"filter=lfs", "merge=lfs", "diff=lfs"}
    binary_markers = {"-text", "text", "binary"}

    for path in root.rglob(".gitattributes"):
        if not path.is_file():
            continue

        try:
            original = path.read_text(encoding="utf-8")
        except UnicodeDecodeError as error:
            raise ValueError(f"Invalid attributes file: {path}") from error

        newline = "\r\n" if "\r\n" in original else "\n"
        trailing_newline = original.endswith("\n")

        out_lines = []
        changed = False
        for line in original.splitlines():
            stripped = line.strip()
            if not stripped or stripped.startswith("#") or "=lfs" not in line:
                out_lines.append(line)
                continue

            tokens = line.split()
            kept = [token for token in tokens if token not in lfs_tokens]
            # Keep dropped LFS binaries marked as binary so the public mirror does
            # not CRLF-mangle them after losing the LFS filter.
            if not any(marker in kept for marker in binary_markers):
                kept.append("-text")

            new_line = " ".join(kept)
            if new_line != line:
                changed = True
            out_lines.append(new_line)

        if not changed:
            continue

        text = newline.join(out_lines)
        if trailing_newline:
            text += newline

        with open(path, "w", encoding="utf-8", newline="") as handle:
            handle.write(text)


if __name__ == "__main__":
    sys.exit(main())
