"""Resolve definition sources against local generator registrations for the editor and offline checks."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path, PureWindowsPath

from jsonschema.exceptions import ValidationError

if __package__:
    from .local_schemas import LocalSchemas, declared_schema
else:
    from local_schemas import LocalSchemas, declared_schema


def _raise(error):
    raise error


def publishing_paths(base, owner, subdir, mount, registration):
    if not isinstance(subdir, str) or not isinstance(mount, str):
        raise ValueError(f"{registration}: expected string source and output paths")
    root = (base / "Data" / subdir).resolve()
    parts = mount.split("/")
    if (PureWindowsPath(subdir).anchor or not root.is_relative_to(base) or parts[:2] != ["", owner]
            or any(p in {"", ".", ".."} for p in parts[2:]) or "\\" in mount):
        raise ValueError(f"{registration}: source or output outside {owner}")
    return root, mount


def _source_files(roots, schemas):
    for root in roots:
        if not root.is_dir():
            raise ValueError(f"Source directory is missing or unavailable: {root}")
    for top in sorted(r for r in roots if not any(parent in roots for parent in r.parents)):
        for directory, children, names in os.walk(top, onerror=_raise):
            base = Path(directory)
            if any((base / child).resolve() != base / child for child in children):
                raise ValueError(f"{base}: indirect source directory")
            for filename in sorted(names):
                path = base / filename
                if path.suffix.lower() != ".json" or path in schemas:
                    continue
                if path.resolve(strict=True) != path:
                    raise ValueError(f"{path}: indirect source file")
                yield path


def scan(repo: Path, extra=(), watch_roots=None, *, authoring_owners=None):
    repo = repo.resolve()
    plugins = {}
    owner_names = set()
    for descriptor in (repo / "Plugins").glob("*/*/*.uplugin"):
        owner = descriptor.stem
        if owner.casefold() in owner_names:
            raise ValueError(f"{descriptor}: duplicate plugin name {owner}")
        owner_names.add(owner.casefold())
        plugins[owner] = descriptor.parent.resolve()
    local = LocalSchemas(repo)
    schemas = local.documents
    routes = {}
    for path, data in schemas.items():
        if "x-alis-generator" not in data:
            continue
        cfg = data["x-alis-generator"]
        if not isinstance(cfg, dict):
            raise ValueError(f"{path}: invalid generator registration")
        if cfg.get("Disabled"):
            continue
        for key in ("TypeName", "DefinitionClass", "GeneratedContentPath"):
            if not isinstance(cfg.get(key), str) or not cfg[key].strip():
                raise ValueError(f"{path}: registration requires {key}")
        name = cfg["TypeName"]
        if "/" in name or name.casefold() in {key.casefold() for key in routes}:
            raise ValueError(f"{path}: invalid or duplicate registration {name!r}")
        plugin = next((name for name, base in plugins.items() if path.is_relative_to(base / "Data/Schemas")), None)
        owner = cfg.get("PluginName", plugin)
        if owner not in plugins:
            raise ValueError(f"{path}: unknown publishing plugin {owner!r}")
        root, mount = publishing_paths(plugins[owner], owner, cfg.get("SourceSubDir", ""), cfg["GeneratedContentPath"], path)
        if not isinstance(cfg.get("GeneratorVersion", 1), int) or cfg.get("GeneratorVersion", 1) < 1:
            raise ValueError(f"{path}: invalid GeneratorVersion")
        for mapping in cfg.get("FieldMappings", []):
            for key in ("JsonPath", "PropertyName"):
                if not isinstance(mapping.get(key), str) or not all(mapping[key].split(".")):
                    raise ValueError(f"{path}: invalid {key} in FieldMappings")
        routes[name] = (path, root, mount)
    # A consuming plugin may publish the same contract into its own mount.
    # Only location is overridable; the schema owner controls import semantics.
    contracts = {name: schemas[schema] for name, (schema, _, _) in routes.items()}
    semantics = {name: name for name in routes}
    types = set(routes)
    for owner, base in plugins.items():
        descriptor = base / (owner + ".uplugin")
        try:
            raw = descriptor.read_bytes()
            entries = json.loads(raw).get("ProjectDefinitionSources", {})
            local.input_hashes[descriptor.as_posix()] = hashlib.md5(raw).hexdigest()
        except ValueError as exc:
            raise ValueError(f"{descriptor}: invalid plugin JSON: {exc}") from exc
        if not isinstance(entries, dict):
            raise ValueError(f"{descriptor}: ProjectDefinitionSources must be an object")
        for semantic, entry in entries.items():
            if semantic not in types or not isinstance(entry, dict) or set(entry) != {"SourceSubDir", "GeneratedContentPath"}:
                raise ValueError(f"{descriptor}: invalid publishing route for {semantic}")
            schema = routes[semantic][0]
            cfg = schemas[schema]["x-alis-generator"]
            source, mount = publishing_paths(base, owner, entry["SourceSubDir"], entry["GeneratedContentPath"], descriptor)
            route = f"{owner}/{semantic}"
            routes[route] = (schema, source, mount)
            contracts[route] = {**schemas[schema], "x-alis-generator": {**cfg, **entry, "PluginName": owner}}
            semantics[route] = semantic
    manual = {}
    for name, schema, source, mount, owner, id_field, asset_class, flatten in extra:
        path, root = Path(schema).resolve(), Path(source).resolve()
        if (name.casefold() in {key.casefold() for key in routes} or path not in schemas
                or owner not in plugins or not root.is_relative_to(plugins[owner])
                or mount.split("/")[:2] != ["", owner] or ".." in mount.split("/") or "\\" in mount):
            raise ValueError(f"Invalid additional registration {name}")
        routes[name] = (path, root, mount)
        contracts[name] = schemas[path]
        semantics[name] = name
        manual[name] = {"IdPropertyName": id_field, "DefinitionClass": asset_class, "FlattenGeneratedPath": flatten == "1"}

    # Cleanup enumerates each class recursively below its published package root.
    # Check every registration, including the default route supplied by a schema.
    by_class = {}
    for name, (schema, source, mount) in routes.items():
        cfg = manual.get(name) or contracts[name]["x-alis-generator"]
        output = PureWindowsPath(mount)
        peers = by_class.setdefault(cfg["DefinitionClass"].casefold(), [])
        for other, other_schema, other_root, other_output in peers:
            if (output.is_relative_to(other_output) or other_output.is_relative_to(output)
                    or schema == other_schema and (source.is_relative_to(other_root) or other_root.is_relative_to(source))):
                raise ValueError(f"{name}: overlapping publishing route with {other}")
        peers.append((name, schema, source, output))

    roots = {root for _, root, _ in routes.values()}
    if authoring_owners is not None:
        enabled = {plugins[name] for name in authoring_owners if name in plugins}
        roots = {root for root in roots if any(root.is_relative_to(base) for base in enabled)}
        return {"watchRoots": sorted(root.as_posix() for root in roots),
                "authoringFiles": sorted(path.as_posix() for path in _source_files(roots, schemas))}

    validators = {schema: local.validator(schema) for schema, _, _ in routes.values()}
    routes_by_root = {}
    for name, (schema, root, _) in routes.items():
        routes_by_root.setdefault((schema, root), []).append(name)

    if watch_roots is not None:
        watch_roots.extend(root.as_posix() for root in sorted(roots))
    files = []
    identities = {}
    packages = {}
    for path in _source_files(roots, schemas):
        text = path.read_text(encoding="utf-8-sig")
        try:
            document = json.loads(text)
        except ValueError as exc:
            raise ValueError(f"Failed to parse JSON {path}: {exc}") from exc
        schema = declared_schema(path, document)
        if schema not in schemas:
            raise ValueError(f"{path}: unknown schema {schema}")
        if schema not in validators:
            if schemas[schema].get("x-alis-generator"):
                raise ValueError(f"{path}: disabled generator registration")
            continue
        matches = [name for parent in path.parents for name in routes_by_root.get((schema, parent), ())]
        if len(matches) != 1:
            raise ValueError(f"{path}: expected one publishing registration for {schema}, got {matches}")
        name = matches[0]
        try:
            validators[schema].validate(document)
        except ValidationError as exc:
            raise ValueError(f"{path} ({schema.name}, {exc.json_path}): {exc.message}") from exc
        except Exception as exc:
            raise ValueError(f"{path}: cannot evaluate {schema}: {exc}") from exc
        cfg = manual.get(name) or schemas[schema]["x-alis-generator"]
        field = cfg.get("IdPropertyName", "Id")
        identity = next((document[k] for k in (field, field[:1].lower() + field[1:], "id") if k in document), None)
        if not isinstance(identity, str) or not identity or identity.casefold() == "none" or any(c in identity for c in "/\\.:") or identity.strip() != identity:
            raise ValueError(f"{path}: invalid asset ID {identity!r}")
        _, root, mount = routes[name]
        parent = Path() if cfg.get("FlattenGeneratedPath") else path.parent.relative_to(root)
        package = (Path(mount.strip("/")) / parent / identity).as_posix()
        for index, key in ((identities, (cfg["DefinitionClass"], identity.casefold())), (packages, package.casefold())):
            if key in index:
                raise ValueError(f"{path}: duplicate identity or output with {index[key]}")
            index[key] = path
        files.append(dict(path=path.as_posix(), type=semantics[name], route=name, package="/" + package, id=identity, data=document,
                          hash=hashlib.md5(text.encode("utf-8")).hexdigest()))
    return dict(schemas={k: v[0].as_posix() for k, v in routes.items()},
                contracts=contracts, files=files, inputHashes=local.input_hashes)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True, type=Path)
    parser.add_argument("--extra", nargs=8, action="append", default=[])
    parser.add_argument("--authoring-owners", nargs="*")
    args = parser.parse_args()
    watch_roots = []
    try:
        result = scan(args.repo, args.extra, watch_roots, authoring_owners=args.authoring_owners)
        if args.authoring_owners is not None:
            print(json.dumps(result))
            sys.exit(0)
        result["watchRoots"] = watch_roots
        for name, contract in result["contracts"].items():
            result["contracts"][name] = {k: contract[k] for k in ("x-alis-generator", "required") if k in contract}
        for row in result["files"]:
            del row["data"]
        print(json.dumps(result))
    except Exception as error:
        print(json.dumps({"watchRoots": watch_roots}))
        sys.exit(str(error))
