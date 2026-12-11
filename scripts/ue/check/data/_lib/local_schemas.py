"""Offline JSON Schema resolution using the physical plugin schema files."""
import hashlib
import json
from pathlib import Path

import jsonschema
from referencing import Registry, Resource
from referencing.jsonschema import DRAFT7


if __package__:
    from .schema_reference import declared_schema
else:
    from schema_reference import declared_schema


class LocalSchemas:
    def __init__(self, repo: Path):
        self.repo = repo.resolve()
        self.documents = {}
        self.input_hashes = {}
        for folder in (repo / "Plugins").glob("*/*/Data/Schemas"):
            for path in folder.rglob("*.schema.json"):
                physical = path.resolve(strict=True)
                if not physical.is_relative_to(folder):
                    raise ValueError(f"{path}: schema outside its owner")
                try:
                    raw = path.read_bytes()
                    self.documents[physical] = json.loads(raw)
                    self.input_hashes[physical.as_posix()] = hashlib.md5(raw).hexdigest()
                except ValueError as exc:
                    raise ValueError(f"{path}: invalid schema JSON: {exc}") from exc
        self.registry = Registry().with_resources(
            (path.as_uri(), Resource.from_contents(doc, default_specification=DRAFT7))
            for path, doc in self.documents.items()
        )
        self.validators = {}

    def validator(self, path: Path, *, include_data_contract=False):
        if path not in self.documents:
            if not include_data_contract or not path.is_relative_to(self.repo) or not path.name.endswith(".schema.json"):
                raise ValueError(f"Unknown local schema: {path}")
            doc = json.loads(path.read_bytes())
            self.documents[path] = doc
            self.registry = self.registry.with_resource(path.as_uri(), Resource.from_contents(doc, default_specification=DRAFT7))
        if path not in self.validators:
            schema = self.documents[path]
            cls = jsonschema.validators.validator_for(schema)
            cls.check_schema(schema)
            self.validators[path] = cls(schema, registry=self.registry, _resolver=self.registry.resolver(path.as_uri()))
        return self.validators[path]
