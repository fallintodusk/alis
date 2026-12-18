"""Validate the final public tree before creating a mirror repository."""

import hashlib
import json
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from functools import partial
from pathlib import Path

from mirror_snapshot import log, phase, progress
from sanitize_public_text import WORKERS, machine_local_paths

ROOT_BLOCKED = set("binaries build content deriveddatacache intermediate saved releases "
                   "artifacts localappdata langchain_env".split())
PLUGIN_BLOCKED = {"binaries", "intermediate", "resources", "thirdparty"}
EXTENSIONS = tuple("." + ext for ext in """
uasset umap ubulk uexp uptnl ushaderbytecode utoc ucas pak dll exe pdb obj lib so dylib
app ipa kdbx pem pfx p12 key png jpg jpeg gif webp bmp tga tiff exr ico psd xcf ai fbx
blend 3ds glb gltf wav mp3 ogg flac mp4 mov avi webm
""".split())
PUBLIC_LIST = "scripts/git/mirror/forbidden_text_patterns.regex"
POINTER = re.compile(rb"version https://git-lfs.github.com/spec/v1\r?\n"
                     rb"oid[ \t\v\f\r]+sha256:[0-9a-f]{64}\r?\nsize[ \t\v\f\r]+[0-9]+\r?(?:\n|$)")


def inventory(root):
    def abort(error):
        raise error

    for directory, dirs, files in os.walk(root, onerror=abort):
        for name in dirs + files:
            path = Path(directory) / name
            rel = path.relative_to(root).as_posix()
            parts = rel.lower().split("/")
            if (parts[0] in ROOT_BLOCKED or ".git" in parts or path.is_symlink()
                    or (parts[0] == "plugins" and PLUGIN_BLOCKED.intersection(parts[2:]))):
                raise ValueError(f"Forbidden path survived filtering: {rel}")
        for name in files:
            path = Path(directory) / name
            rel = path.relative_to(root).as_posix()
            if rel.lower().endswith(EXTENSIONS) or not path.is_file():
                raise ValueError(f"Forbidden file type survived filtering: {rel}")
            yield rel


def inspect_file(root, rel):
    data = (root / rel).read_bytes()
    if b"\0" in data:
        raise ValueError(f"Binary-like file survived filtering: {rel}")
    if POINTER.match(data):
        raise ValueError(f"Git LFS pointer survived filtering: {rel}")
    lines = machine_local_paths.machine_path_lines(data.decode("utf-8", errors="ignore"))
    if lines:
        raise ValueError(f"machine-local path in published file: {rel} (lines {lines})")
    # Match the Git blob ID of the exact bytes inspected above, before any clean filter.
    blob = hashlib.sha1(f"blob {len(data)}\0".encode("ascii"), usedforsecurity=False)
    blob.update(data)
    return blob.hexdigest()


def verify_tree(expected, listing):
    staged = {}
    for record in listing.split(b"\0"):
        if not record:
            continue
        metadata, raw_path = record.split(b"\t", 1)
        mode, kind, oid = metadata.split()
        path = raw_path.decode("utf-8")
        if mode not in (b"100644", b"100755") or kind != b"blob" or path in staged:
            raise ValueError(f"Unexpected staged entry: {path}")
        staged[path] = oid.decode("ascii")
    if not expected or expected != staged:
        missing = expected.keys() - staged.keys()
        extra = staged.keys() - expected.keys()
        changed = {path for path in expected.keys() & staged.keys() if expected[path] != staged[path]}
        example = min(missing | extra | changed, default="<empty>")
        raise ValueError(f"Staged tree differs from validated snapshot: {len(missing)} missing, "
                         f"{len(extra)} extra, {len(changed)} changed (first: {example})")
    log(f"Verified {len(staged):,} staged paths and blob IDs against validated bytes")


def patterns(path):
    return b"".join(line + b"\n" for line in path.read_bytes().replace(b"\r", b"").split(b"\n")
                    if line.strip() and not line.lstrip().startswith(b"#"))


def batches(files):
    batch = []
    size = 0
    for rel in files:
        if batch and (size + len(rel) > 16000 or len(batch) == 256):
            yield batch
            batch = []
            size = 0
        batch.append(rel)
        size += len(rel) + 3
    if batch:
        yield batch


def scan(root, files, rules):
    # Keep GNU ERE semantics and never echo a rejected line or pattern.
    result = subprocess.run(["grep", "-a", "-nHZ", "-E", "-f", "-", "--", *("./" + rel for rel in files)],
                            input=rules, cwd=root, capture_output=True,
                            env=dict(os.environ, LC_ALL="C"))
    if result.returncode == 1:
        return
    if result.returncode != 0:
        raise ValueError("Forbidden-content scan failed to read files or compile patterns")
    match = re.match(rb"([^\0]+)\0([0-9]+):", result.stdout)
    if not match:
        raise ValueError("Forbidden content matched (unrecognized grep output)")
    rel = match[1].decode("utf-8", errors="replace").removeprefix("./")
    raise ValueError(f"Forbidden content matched at {rel}:{int(match[2])}")


def validate(root, private_path, public_path):
    private = patterns(private_path)
    if not private:
        raise ValueError("Private forbidden patterns file has no active patterns")
    combined = private + patterns(public_path)
    log("Check final paths, file types and regular files")
    files = sorted(inventory(root))
    if not files:
        raise ValueError("Empty mirror snapshot")
    log(f"Scan {len(files):,} files for forbidden text, binary data, LFS pointers and machine paths "
        f"({WORKERS} processes, 4 grep threads)")
    with ThreadPoolExecutor(max_workers=4) as pool, ProcessPoolExecutor(max_workers=WORKERS) as cpu:
        start = time.monotonic()
        checks = cpu.map(partial(inspect_file, root), files, chunksize=8)
        scans = [pool.submit(scan, root, batch, combined)
                 for batch in batches(rel for rel in files if rel.lower() != PUBLIC_LIST)]
        for rel in files:
            if rel.lower() == PUBLIC_LIST:
                scans.append(pool.submit(scan, root, [rel], private))
        list(progress("Forbidden text batches", (job.result() for job in scans), len(scans), start))
        hashes = list(progress("Binary, LFS and machine path checks", checks, len(files), start))
    checker = Path(__file__).resolve().parents[2] / "ue/check/governance/validate_text_format.py"
    with phase("Check text character sets and ASCII paths"):
        subprocess.run([sys.executable, str(checker), "--root", str(root), "--all-text"], check=True)
    return dict(zip(files, hashes, strict=True))


if __name__ == "__main__":
    try:
        if sys.argv[1] == "--verify-tree":
            with phase("Compare staged tree with validated inventory"):
                verify_tree(json.loads(Path(sys.argv[2]).read_bytes()), sys.stdin.buffer.read())
        else:
            with phase("Validate public tree"):
                inventory_path = Path(sys.argv[4])
                validated = validate(*map(Path, sys.argv[1:4]))
                inventory_path.write_bytes(json.dumps(validated).encode("ascii"))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"[FAIL] {error}", file=sys.stderr)
        sys.exit(1)
