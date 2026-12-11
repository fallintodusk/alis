import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from _lib import discovery, schema_validator
from _lib.definition_sources import scan


class ContentValidationTests(unittest.TestCase):
    def setUp(self):
        scratch = discovery.repo_root() / "tmp/editor/definition_discovery/tests"
        scratch.mkdir(parents=True, exist_ok=True)
        run = tempfile.TemporaryDirectory(dir=scratch)
        self.addCleanup(run.cleanup)
        self.root = Path(run.name)
        self.plugin = self.root / "Plugins/Resources/ProjectObject"
        self.content = self.plugin / "Content"
        self.content.mkdir(parents=True)
        (self.plugin / "ProjectObject.uplugin").write_text("{}")
        self.schema_dir = self.plugin / "Data/Schemas"
        self.schema_dir.mkdir(parents=True)
        for name in ("Audio", "Object", "Dialogue"):
            self.write(self.schema_dir / f"{name}.schema.json", {
                "type": "object", "required": ["id"],
                "x-alis-generator": {"TypeName": name, "DefinitionClass": name,
                                     "SourceSubDir": "../Content", "GeneratedContentPath": "/ProjectObject/Published"}
            })
        self.write(self.schema_dir / "Specialist.schema.json", {"type": "object"})

    @staticmethod
    def write(path, data):
        path.write_text(json.dumps(data), encoding="utf-8")

    def test_names_and_property_order_do_not_select_handlers(self):
        cases = {"Audio": "Loot_Container", "Object": "AUDIO_Box", "Dialogue": "Chat", "Specialist": "Shared"}
        for name, file in cases.items():
            self.write(self.content / (file + ".json"),
                       {"id": file, "nodes": {}, "$schema": f"../Data/Schemas/{name}.schema.json"})
        with patch.object(discovery, "repo_root", return_value=self.root):
            self.assertEqual(list(discovery.discover_audio_presets()), ["Loot_Container"])
            self.assertEqual(list(discovery.discover_object_definitions()), ["AUDIO_Box"])
            self.assertEqual(list(discovery.discover_dialogue_trees()), ["Chat"])

    def test_missing_schema_refused_by_both_checks(self):
        self.write(self.content / "Loot_Box.json", {"id": "Loot_Box"})
        with self.assertRaisesRegex(ValueError, "relative .schema"):
            scan(self.root)
        with patch.object(schema_validator, "repo_root", return_value=self.root):
            errors = schema_validator.validate_file(self.content / "Loot_Box.json")
            self.assertIn("missing $schema", errors[0].message)

    def test_two_publishers_share_one_contract(self):
        sound = self.plugin.parent / "ProjectAudio"
        sources = sound / "Data/Presets"
        sources.mkdir(parents=True)
        self.write(sound / "ProjectAudio.uplugin", {"ProjectDefinitionSources": {
            "Audio": {"SourceSubDir": "Presets", "GeneratedContentPath": "/ProjectAudio/Presets"}}})
        self.write(self.content / "First.json", {"id": "First", "$schema": "../Data/Schemas/Audio.schema.json"})
        self.write(sources / "Second.json", {"id": "Second", "$schema": "../../../ProjectObject/Data/Schemas/Audio.schema.json"})
        batch = scan(self.root)
        self.assertEqual({(row["type"], row["package"]) for row in batch["files"]},
                         {("Audio", "/ProjectAudio/Presets/Second"), ("Audio", "/ProjectObject/Published/First")})
        with patch.object(discovery, "repo_root", return_value=self.root):
            self.assertEqual(set(discovery.discover_audio_presets()), {"First", "Second"})

    def test_repair_uses_publisher_roots_and_preserves_specialist_sources(self):
        publisher = self.plugin.parent / "Publisher"
        data = publisher / "Data"
        data.mkdir(parents=True)
        self.write(publisher / "Publisher.uplugin", {"ProjectDefinitionSources": {
            "Audio": {"SourceSubDir": "", "GeneratedContentPath": "/Publisher/Presets"}}})
        schemas = data / "Schemas"
        schemas.mkdir()
        self.write(schemas / "Other.schema.json", {"type": "object"})
        self.write(data / "Birds.json", {"$schema": "Schemas/Other.schema.json"})
        self.write(data / "Song.json", {"$schema": "../../ProjectObject/Data/Schemas/Audio.schema.json"})
        result = scan(self.root, authoring_owners=["Publisher"])
        self.assertEqual(result["watchRoots"], [data.as_posix()])
        self.assertEqual(set(result["authoringFiles"]), {(data / f).as_posix() for f in ("Birds.json", "Song.json")})
        self.assertEqual(scan(self.root, authoring_owners=[])["authoringFiles"], [])

    def test_none_is_not_an_asset_id(self):
        self.write(self.content / "Never.json", {"id": "nOnE", "$schema": "../Data/Schemas/Object.schema.json"})
        with self.assertRaisesRegex(ValueError, "invalid asset ID"):
            scan(self.root)

    def test_schema_defaults_cannot_share_a_class_and_output_tree(self):
        source = self.plugin / "Data/Other"
        source.mkdir()
        contract = json.loads((self.schema_dir / "Audio.schema.json").read_bytes())
        contract["x-alis-generator"].update(TypeName="Other", SourceSubDir="Other",
                                           GeneratedContentPath="/ProjectObject/Published/Sub")
        self.write(self.schema_dir / "Other.schema.json", contract)
        with self.assertRaisesRegex(ValueError, "overlapping"):
            scan(self.root)

    def test_cross_refs_use_the_published_object_path(self):
        from _lib.reporting import ErrorCollector
        from validate_audio_refs import validate_audio_refs
        from validate_dialogue_refs import validate_dialogue_refs
        for kind in ("Audio", "Dialogue"):
            self.write(self.content / (kind + ".json"),
                       {"id": kind, "nodes": {}, "$schema": f"../Data/Schemas/{kind}.schema.json"})
        for root, suffix, count in (("/ProjectObject/Published", None, 0), ("/Other/Published", None, 3),
                                    ("/ProjectObject/Wrong", None, 3), ("/ProjectObject/Published", "Wrong", 3)):
            audio = f"{root}/Audio.{suffix or 'Audio'}"
            dialogue = f"{root}/Dialogue.{suffix or 'Dialogue'}"
            self.write(self.content / "Object.json", {"id": "Host", "$schema": "../Data/Schemas/Object.schema.json",
                       "capabilities": [{"properties": {"AudioPresetAsset": audio, "DialogueTreeAsset": dialogue}}]})
            self.write(self.content / "Dialogue.json", {"id": "Dialogue", "$schema": "../Data/Schemas/Dialogue.schema.json",
                       "nodes": {"entry": {"actions": ["dialogue.set_tree:" + dialogue]}}})
            discovery._batch.cache_clear()
            with patch.object(discovery, "repo_root", return_value=self.root):
                errors = ErrorCollector()
                validate_audio_refs(errors)
                validate_dialogue_refs(errors)
                self.assertEqual(errors.count(), count)

    def test_owner_cannot_redirect_output_or_override_import(self):
        descriptor = self.plugin / "ProjectObject.uplugin"
        route = {"SourceSubDir": "Schemas", "GeneratedContentPath": "/ProjectObject/Published/Sub"}
        for changes, reason in (({}, "overlapping"), ({"GeneratedContentPath": "/Other"}, "outside"),
                                ({"SourceSubDir": "../../Other"}, "outside"), ({"TypeName": "Other"}, "invalid")):
            with self.subTest(changes=changes):
                self.write(descriptor, {"ProjectDefinitionSources": {"Audio": {**route, **changes}}})
                with self.assertRaisesRegex(ValueError, reason):
                    scan(self.root)

    def test_schema_files_under_a_source_root_are_contracts(self):
        path = self.schema_dir / "Audio.schema.json"
        contract = json.loads(path.read_bytes())
        contract["x-alis-generator"]["SourceSubDir"] = ""
        self.write(path, contract)
        self.write(self.plugin / "Data/Ambient.json", {"id": "Ambient", "$schema": "Schemas/Audio.schema.json"})
        self.assertEqual([row["id"] for row in scan(self.root)["files"]], ["Ambient"])

    def test_collisions_use_identity_and_destination(self):
        first = {"id": "Same", "$schema": "../Data/Schemas/Object.schema.json"}
        self.write(self.content / "a.json", first)
        second = dict(first, id="same")
        for contract in ("Object", "Audio"):
            second["$schema"] = f"../Data/Schemas/{contract}.schema.json"
            self.write(self.content / "b.json", second)
            with self.assertRaisesRegex(ValueError, "duplicate identity or output"):
                scan(self.root)
