"""Check the draft exchange and its examples independently of a Java conversion."""

import hashlib
import json
import math
import re
import sys
import unittest
from copy import deepcopy
from pathlib import Path

from jsonschema import Draft202012Validator, FormatChecker


ROOT = Path(__file__).resolve().parents[3]
CONTRACT = ROOT / "docs/world/reconstruction/osm2world"


sys.path.insert(0, str(ROOT / "tools"))
from World.tests.osm2world_geography import GeographicExampleChecks


class ReconstructionContractTests(GeographicExampleChecks, unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.schema = json.loads((CONTRACT / "exchange.schema.json").read_text(encoding="ascii"))
        Draft202012Validator.check_schema(cls.schema)
        document = (CONTRACT / "contract.md").read_text(encoding="ascii")
        sections = re.split(r"^#{2,3} (.+)$", document, flags=re.MULTILINE)
        samples = {}
        for title, body in zip(sections[1::2], sections[2::2]):
            pairs = re.findall(r"^\*\*([^\n]+)\*\*\n\n```json\n(.*?)\n```", body, re.MULTILINE | re.DOTALL)
            samples[title] = {label: json.loads(raw) for label, raw in pairs}
            if len(samples[title]) != body.count("```json"):
                raise ValueError(f"Unlabelled or duplicate example in {title}")
        cls.configuration = samples["Prepare"]["Configuration"]
        cls.rules = cls.configuration["rules"]["standard"]
        building = samples["One building"]
        cls.building, cls.batch, cls.live = building["Request"], building["Batch"], building["Result"]
        area = samples["Geographic area"]
        cls.area, cls.saved = area["Request"], area["Result"]

    def check_payload(self, name, value, *, valid=True):
        schema = {"$defs": self.schema["$defs"], "$ref": f"#/$defs/{name}"}
        validator = Draft202012Validator(schema, format_checker=FormatChecker())
        if valid:
            validator.validate(value)
        else:
            self.assertFalse(validator.is_valid(value), (name, value))

    def check_request(self, request):
        self.check_payload("Request", request)
        bounds = request["bounds"]
        for axis in ("lat", "lon"):
            self.assertLess(bounds["min" + axis], bounds["max" + axis], "invalid bounds")
        cells = [tuple(tile["cell"]) for tile in request.get("tiles", [])]
        self.assertEqual(len(set(cells)), len(cells), "duplicate cell")

    def check_complete(self, request, result, *, streaming):
        self.check_request(request)
        self.check_payload("Result", result)
        self.assertEqual(result["status"], "complete")
        self.assertEqual(request["requestId"], result["requestId"])
        if request["cache"] == "only":
            self.assertTrue(result["reused"])
        if request["cache"] == "refresh":
            self.assertFalse(result["reused"])
        if not streaming and not request["persist"]:
            self.assertTrue(result["reused"], "no delivery")
        self.assertEqual("snapshot" in result, request["persist"] or not streaming)
        if request.get("measure"):
            self.assertIn("work", result)

    def index_by_id(self, owner, field):
        records = owner.get(field, [])
        index = {record["id"]: record for record in records}
        self.assertEqual(len(index), len(records), f"duplicate {field} ID")
        return index

    def check_rectangular_fit(self, opening, wall, panel, item):
        # The example uses straight wall panels with rectangular cuts and aligned frames.
        pose = wall["pose"]
        angle = math.radians(pose["yawDeg"])
        self.assertAlmostEqual(math.remainder(item["pose"]["yawDeg"] - pose["yawDeg"], 360), 0)
        dx, dy, dz = (a - b for a, b in zip(item["pose"]["origin"], pose["origin"]))
        along = dx * math.cos(angle) + dy * math.sin(angle)
        inward = dy * math.cos(angle) - dx * math.sin(angle)
        self.assertAlmostEqual(inward, opening["inset"], msg="frame inset")
        self.assertLessEqual(opening["inset"] + opening["frameDepth"], panel["wall"]["thicknessM"])
        ring = opening["cutout"]["outer"]
        self.assertFalse(opening["cutout"]["holes"])
        self.assertEqual(len(ring), 5)
        self.assertEqual(ring[0], ring[-1])
        xs, zs = zip(*ring)
        left, right, bottom, top = min(xs), max(xs), min(zs), max(zs)
        self.assertEqual({tuple(point) for point in ring}, {(x, z) for x in (left, right) for z in (bottom, top)})
        for a, b in zip(ring, ring[1:]):
            self.assertNotEqual(a[0] == b[0], a[1] == b[1])
        width, depth, height = panel["size"]
        profile = panel["wall"]
        self.assertEqual(profile["thicknessM"], depth)
        self.assertEqual(profile["baseline"], [[0, 0], [width, 0]])
        self.assertEqual(profile["bottom"], [[0, 0], [width, 0]])
        self.assertEqual(profile["top"], [[0, height], [width, height]], "wall profile height")
        self.assertTrue(0 <= left < right <= width and 0 <= bottom < top <= height, "cutout outside wall")
        for start, low, high, outer, clear in zip(
                (along, dz), (left, bottom), (right, top), opening["outerWH"], opening["clearWH"]):
            self.assertLessEqual(clear, outer)
            self.assertTrue(low - 1e-7 <= start and start + outer <= high + 1e-7, "frame outside cutout")

    def check_contact(self, surface, contact):
        x, y, z = contact
        west, south, east, north = surface["bounds"]
        self.assertTrue(west <= x <= east and south <= y <= north)
        vertices = surface["vertices"]
        covered = False
        for triangle in surface["triangles"]:
            self.assertLess(max(triangle), len(vertices))
            (ax, ay, az), (bx, by, bz), (cx, cy, cz) = (vertices[i] for i in triangle)
            # Barycentric weights in the horizontal projection.
            area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
            if area == 0:
                continue
            u = ((x - ax) * (cy - ay) - (y - ay) * (cx - ax)) / area
            v = ((bx - ax) * (y - ay) - (by - ay) * (x - ax)) / area
            if min(u, v, 1 - u - v) >= -1e-10:
                self.assertAlmostEqual(z, az + u * (bz - az) + v * (cz - az), msg="contact elevation")
                covered = True
        self.assertTrue(covered, "uncovered entrance contact")

    def check_estimate(self, request, property_name):
        allowed = self.configuration["rules"][request["rules"]]["allowEstimates"]
        self.assertIn(property_name, allowed, f"prohibited estimate: {property_name}")

    def check_evidence(self, request, records, property_name):
        for record in records:
            if record["method"] in ("inferred", "default"):
                self.check_estimate(request, property_name)
            self.assertIn(record["source"], request["sources"])
            name = request["sources"][record["source"]]
            self.assertEqual(record["revision"], self.configuration["sources"][name]["revision"])

    def check_building_stream(self, request, batches):
        required = set(request["require"])
        definitions, objects = {}, {}
        for sequence, batch in enumerate(batches):
            self.check_payload("Batch", batch)
            self.assertEqual(sequence, batch["sequence"])
            for definition in batch["definitions"]:
                self.assertNotIn(definition["id"], definitions)
                definitions[definition["id"]] = definition
            for obj in batch["objects"]:
                self.assertNotIn(obj["id"], objects)
                objects[obj["id"]] = obj
                for item in obj.get("placements", []):
                    self.assertIn(item["definitionId"], definitions)

        key = request["objectId"]
        owners = [obj for obj in objects.values()
                  if key in obj["sourceIds"] or key == obj.get("relationId")
                  or any(part["sourceId"] == key for part in obj.get("parts", []))]
        self.assertEqual(len(owners), 1, "expected one source owner")
        building, = owners
        self.assertEqual(building["kind"], "building")
        parts = self.index_by_id(building, "parts")
        levels = {key: self.index_by_id(part, "levels") for key, part in parts.items()}
        for part_levels in levels.values():
            for level in part_levels.values():
                self.assertLessEqual(level["clearHeight"], level["levelHeight"], "clearance exceeds level height")
        if "levelHeights" in required:
            for part in parts.values():
                self.assertTrue(part["levels"], "missing levels")
        placements = self.index_by_id(building, "placements")
        if request["detail"] == "components":
            self.assertTrue(placements, "missing placements")
        for item in placements.values():
            self.assertIn(item["partId"], parts)
            role = definitions[item["definitionId"]]["role"]
            if role in {"wall", "door", "window"} and "levelHeights" in required:
                self.assertIn("levelId", item)
                if role == "wall":
                    level = levels[item["partId"]].get(item["levelId"])
                    self.assertIsNotNone(level)
                    self.assertAlmostEqual(item["pose"]["origin"][2], level["floorZ"])
            if "levelId" in item:
                self.assertIn(item["levelId"], levels[item["partId"]])
        openings = building.get("openings", [])
        if "openingFits" in required:
            expected = {p["id"] for p in placements.values()
                        if definitions[p["definitionId"]]["role"] in ("door", "window")}
            self.assertTrue(expected)
            self.assertCountEqual(expected, [o["occurrenceId"] for o in openings])
        entrance = False
        for opening in openings:
            self.assertIn(opening["wallId"], placements)
            self.assertIn(opening["occurrenceId"], placements)
            wall = placements[opening["wallId"]]
            item = placements[opening["occurrenceId"]]
            self.assertEqual(definitions[wall["definitionId"]]["role"], "wall")
            self.assertEqual(wall["partId"], item["partId"])
            self.assertEqual(wall.get("levelId"), item.get("levelId"))
            shape = definitions[item["definitionId"]]
            self.assertEqual(shape["size"], [opening["outerWH"][0], opening["frameDepth"], opening["outerWH"][1]])
            self.assertEqual(item["pose"]["origin"][2], opening["sillZ"])
            self.check_rectangular_fit(opening, wall, definitions[wall["definitionId"]], item)
            if shape["role"] == "door" and "contact" in opening:
                self.assertIn(opening["approachSurfaceId"], objects)
                surface = objects[opening["approachSurfaceId"]]
                self.assertEqual(surface["kind"], "terrain")
                self.check_contact(surface, opening["contact"])
                width = definitions[wall["definitionId"]]["size"][0]
                self.check_approach(surface, opening["contact"], wall["pose"]["yawDeg"], width)
                entrance = True
        if "entranceContact" in required:
            self.assertTrue(entrance, "missing entrance contact")
        self.check_site(request, building)
        self.check_support(building, objects)
        paths = {"/outline", "/supportZ", "/placements", "/openings", "/openings/0/contact"}
        for index in range(len(parts)):
            paths.update(f"/parts/{index}/{field}" for field in ("footprint", "baseHeight", "topHeight", "levels"))
        self.assertFalse(paths.difference(building["provenance"]), "missing property evidence")
        for obj in objects.values():
            for pointer, records in obj["provenance"].items():
                self.check_evidence(request, records, pointer.rsplit("/", 1)[-1])
                value = obj
                for token in pointer[1:].split("/"):
                    token = token.replace("~1", "/").replace("~0", "~")
                    if isinstance(value, list):
                        self.assertRegex(token, r"^(0|[1-9][0-9]*)$")
                        self.assertLess(int(token), len(value))
                        value = value[int(token)]
                    else:
                        self.assertIn(token, value)
                        value = value[token]
        for owner in [*definitions.values(), *placements.values()]:
            for material in owner.get("materials", owner.get("materialOverrides", {})).values():
                if material["basis"] == "default":
                    self.check_estimate(request, "materials")
                self.check_evidence(request, material.get("evidence", []), "materials")

    def test_complete_building_respects_estimate_policy(self):
        self.configuration = deepcopy(self.configuration)
        rules = self.configuration["rules"][self.building["rules"]]
        allowed = set(rules["allowEstimates"])
        for key in ("footprint", "levels", "placements", "openings", "baseHeight", "materials", None):
            with self.subTest(prohibited=key):
                rules["allowEstimates"] = sorted(allowed - {key}) if key else []
                with self.assertRaisesRegex(AssertionError, f"prohibited estimate: {key or ''}"):
                    self.check_building_stream(self.building, [self.batch])
        rules["allowEstimates"] = sorted(allowed - {"topHeight"})
        self.check_building_stream(self.building, [self.batch])

    def test_rectangular_opening_fit(self):
        batch = deepcopy(self.batch)
        _, building = batch["objects"]
        placements = self.index_by_id(building, "placements")
        opening = building["openings"][0]
        wall = placements[opening["wallId"]]
        door = placements[opening["occurrenceId"]]
        x, y, z = wall["pose"]["origin"]
        wall["pose"]["yawDeg"] = door["pose"]["yawDeg"] = 90
        door["pose"]["origin"] = [x - opening["inset"], y + 0.4456636916, z]
        opening["contact"] = [x, y + 0.9856636916, 10]
        self.check_building_stream(self.building, [batch])
        lowered = deepcopy(batch)
        for point in lowered["definitions"][0]["wall"]["top"]:
            point[1] = 1.9
        with self.assertRaisesRegex(AssertionError, "wall profile height"):
            self.check_building_stream(self.building, [lowered])
        for axis, offset in ((1, 5), (0, 0.02)):
            with self.subTest(axis=axis):
                moved = deepcopy(batch)
                items = self.index_by_id(moved["objects"][1], "placements")
                items[door["id"]]["pose"]["origin"][axis] += offset
                with self.assertRaisesRegex(AssertionError, "cutout|inset"):
                    self.check_building_stream(self.building, [moved])

    def test_entrance_triangle_support(self):
        batch = deepcopy(self.batch)
        terrain, _ = batch["objects"]
        self.assertIn([0, 2, 3], terrain["triangles"])
        terrain["triangles"].remove([0, 2, 3])
        with self.assertRaisesRegex(AssertionError, "uncovered"):
            self.check_building_stream(self.building, [batch])

        batch = deepcopy(self.batch)
        terrain, building = batch["objects"]
        for vertex, rise in zip(terrain["vertices"], (0, 0, 0.12, 0.12)):
            vertex[2] += rise
        with self.assertRaisesRegex(AssertionError, "elevation"):
            self.check_building_stream(self.building, [batch])
        building["openings"][0]["contact"][2] = 10.03
        self.check_building_stream(self.building, [batch])

    def test_required_building_links_and_evidence(self):
        for defect in ("height", "support", "level", "wrong level", "revision", "gap", "overlap", "grade"):
            with self.subTest(defect=defect):
                batch = deepcopy(self.batch)
                terrain, building = batch["objects"]
                if defect == "height":
                    del building["provenance"]["/parts/0/topHeight"]
                elif defect == "support":
                    del building["supportIds"]
                elif defect == "level":
                    for item in building["placements"]:
                        del item["levelId"]
                elif defect == "wrong level":
                    for item in building["placements"]:
                        item["levelId"] = "l1"
                elif defect == "revision":
                    terrain["provenance"]["/vertices"][0]["revision"] = "stale"
                elif defect == "gap":
                    terrain["triangles"].pop(0)
                elif defect == "overlap":
                    terrain["triangles"].append([0, 1, 2])
                else:
                    terrain["vertices"][1][2] += 1
                with self.assertRaises(AssertionError):
                    self.check_building_stream(self.building, [batch])

    def test_material_origin(self):
        material = dict(self.batch["definitions"][0]["materials"]["face"],
                        basis="mapped", sourceTags={"material": "brick"})
        self.check_payload("Material", material, valid=False)

    def test_duplicate_building_identifiers(self):
        for field in ("parts", "levels", "placements"):
            with self.subTest(field=field):
                batch = deepcopy(self.batch)
                building = batch["objects"][1]
                owner = building["parts"][0] if field == "levels" else building
                owner[field].append(deepcopy(owner[field][0]))
                with self.assertRaisesRegex(AssertionError, "duplicate " + field):
                    self.check_building_stream(self.building, [batch])

    def test_level_height_and_finished_clearance(self):
        batch = deepcopy(self.batch)
        building = batch["objects"][1]
        part, = building["parts"]
        levels = part["levels"]
        for field in ("levelHeight", "clearHeight"):
            self.check_payload("Level", {k: v for k, v in levels[0].items() if k != field}, valid=False)

        # This fixture has three equal levels, a slab on each and a flat roof.
        bottom = building["supportZ"] + part["baseHeight"]
        for index, level in enumerate(levels):
            self.assertAlmostEqual(level["levelHeight"], 2.5)
            self.assertAlmostEqual(level["floorZ"] - bottom, 0.15)
            bottom += level["levelHeight"]
            ceiling = level["floorZ"] + level["clearHeight"]
            self.assertAlmostEqual(bottom - ceiling, 0.15 if index == len(levels) - 1 else 0)
        self.assertAlmostEqual(bottom, building["supportZ"] + part["topHeight"])
        levels[0]["clearHeight"] = levels[0]["levelHeight"] + 0.01
        with self.assertRaisesRegex(AssertionError, "clearance exceeds"):
            self.check_building_stream(self.building, [batch])

    def test_building_selection_and_definitions_across_batches(self):
        self.check_building_stream(self.building, [self.batch])
        terrain, building = self.batch["objects"]
        self.check_building_stream(self.building, [
            {**self.batch, "objects": []},
            {"sequence": 1, "definitions": [], "objects": [building]},
            {"sequence": 2, "definitions": [], "objects": [terrain]},
        ])
        part, = building["parts"]
        self.assertEqual(len(part["levels"]), 3)
        self.assertEqual(part["topHeight"], 7.5)
        self.assertNotEqual(building["outline"], part["footprint"])
        a, b, c, *_ = part["footprint"]["outer"]
        evidence = building["provenance"]
        height = float(building["tags"]["height"])
        self.assertEqual(part["topHeight"], height)
        nominal = evidence["/parts/0/levels"][0]["parameters"]["floorHeightM"]
        self.assertEqual(nominal, self.rules["floorHeightM"])
        self.assertEqual(len(part["levels"]), math.floor(height / nominal + 0.5))
        fit, = evidence["/placements"]
        self.check_payload("Evidence", {k: v for k, v in fit.items() if k != "parameters"}, valid=False)
        panel = self.index_by_id(self.batch, "definitions")["bay"]
        length = math.dist(a, b)
        count = math.ceil(length / fit["parameters"]["maxPanelWidthM"])
        self.assertAlmostEqual(panel["size"][0], length / count)
        self.assertEqual(panel["size"][1], fit["parameters"]["wallThicknessM"])
        self.assertEqual(panel["size"][2], part["levels"][0]["clearHeight"])
        self.assertAlmostEqual(length, 15.7706190658)
        self.assertAlmostEqual(math.dist(b, c), 5.3121967318)
        door, window = building["openings"]
        self.assertAlmostEqual(door["sillZ"] - door["contact"][2], 0.15)
        self.assertEqual([p["definitionId"] for p in building["placements"][:2]], ["bay", "bay"])
        for change in (
            {"parts": [{**part, "levels": []}]},
            {"placements": []},
            {"openings": []},
            {"openings": [{k: v for k, v in door.items() if k not in ("contact", "approachSurfaceId")}, window]},
            {"openings": [{**door, "approachSurfaceId": "missing"}, window]},
        ):
            batch = {**self.batch, "objects": [terrain, {**building, **change}]}
            with self.subTest(field=next(iter(change))):
                self.check_payload("Batch", batch)
                with self.assertRaises(AssertionError):
                    self.check_building_stream(self.building, [batch])

    def test_part_selects_one_owner(self):
        batch = deepcopy(self.batch)
        building = batch["objects"][1]
        building.update(id="relation/90", relationId="relation/90", sourceIds=["way/10"])
        self.check_building_stream(self.building, [batch])
        self.check_building_stream({**self.building, "objectId": "relation/90"}, [batch])
        with self.assertRaisesRegex(AssertionError, "one source owner"):
            self.check_building_stream({**self.building, "objectId": "way/11"}, [batch])
        batch["objects"].append({**building, "id": "relation/91", "relationId": "relation/91"})
        with self.assertRaisesRegex(AssertionError, "one source owner"):
            self.check_building_stream(self.building, [batch])

    def test_reference_only_and_streamed_hits(self):
        for persist in (False, True):
            for streaming in (False, True):
                request = {**self.area, "cache": "only", "persist": persist}
                result = {**self.saved, "reused": True}
                if streaming and not persist:
                    del result["snapshot"]
                self.check_complete(request, result, streaming=streaming)
        request = {**self.area, "persist": False}
        self.check_complete(request, {**self.saved, "reused": True}, streaming=False)
        with self.assertRaises(AssertionError):
            self.check_complete(request, self.saved, streaming=False)
        with self.assertRaises(AssertionError):
            self.check_complete(request, {**self.live, "requestId": request["requestId"], "reused": True},
                                streaming=False)

    def test_selective_snapshot_read_after_incremental_replacement(self):
        document = (CONTRACT / "snapshot.md").read_text(encoding="ascii")
        files = {path: raw.encode() for path, raw in re.findall(
            r"^## `([^`]+)`\n\n```json\n(.*?)^```", document, re.MULTILINE | re.DOTALL)}
        files["exchange.schema.json"] = (CONTRACT / "exchange.schema.json").read_text(encoding="ascii").encode()
        reads = []

        def read(ref, kind):
            reads.append(ref["path"])
            raw = files[ref["path"]]
            self.assertEqual(len(raw), ref["bytes"])
            self.assertEqual(hashlib.sha256(raw).hexdigest(), ref["sha256"])
            data = json.loads(raw)
            if kind:
                self.check_payload(kind, data)
            return data

        def write(path, data):
            self.assertNotIn(path, files)
            raw = files[path] = json.dumps(data).encode()
            return {"path": path, "bytes": len(raw), "sha256": hashlib.sha256(raw).hexdigest()}

        original = "world/slice-1/manifest.json"
        root = json.loads(files[original])
        self.check_payload("Manifest", root)
        self.check_payload("Manifest", {k: v for k, v in root.items() if k != "settingsSha256"}, valid=False)
        self.assertEqual(root["request"]["frame"], self.area["frame"])
        self.assertEqual(set(root["sources"]), set(root["request"]["sources"].values()))
        self.assertEqual(read(root["schemaRef"], None), self.schema)
        self.assertEqual(read(root["definitionIndex"], "IndexPage")["entries"], [])
        entries = read(root["objectIndex"], "IndexPage")["entries"]
        self.assertEqual(entries, read(root["spatialIndex"], "IndexPage")["entries"])
        first, second = entries
        ponds = [read(entry["block"], "Object") for entry in entries]
        self.assertEqual([obj["id"] for obj in ponds], [entry["key"] for entry in entries])
        self.assertEqual(set(reads), set(files) - {original})

        reads.clear()
        spatial = read(root["spatialIndex"], "IndexPage")
        matches = []
        for entry in spatial["entries"]:
            west, south, east, north = entry["bounds"]
            if west <= 380105 <= east and south <= 6184205 <= north:
                matches.append(read(entry["block"], "Object"))
        self.assertEqual(matches, [ponds[0]])
        self.assertNotIn(second["block"]["path"], reads)

        # A synthetic boundary can be read independently of either object block.
        municipal = {**root, "request": {**root["request"], "boundaryId": "relation/1"}}
        self.check_payload("Manifest", municipal, valid=False)
        boundary = [{"outer": [[380099, 6184199], [380211, 6184199], [380211, 6184211],
                               [380099, 6184211], [380099, 6184199]], "holes": []}]
        municipal["boundary"] = write("blocks/boundary.json", boundary)
        self.check_payload("Manifest", municipal)
        self.assertEqual(read(municipal["boundary"], "Boundary"), boundary)
        self.check_payload("Manifest", {**root, "boundary": municipal["boundary"]}, valid=False)

        # A smaller selection drops the eastern pond and reuses the western block.
        page = write("blocks/west.json", {"entries": [first]})
        request = {**root["request"], "requestId": "west", "baseRevision": root["revision"],
                   "bounds": {**root["request"]["bounds"], "maxlon": 49.08814}}
        self.check_request(request)
        current = write("world/slice-2/manifest.json", {
            **root, "revision": "slice-2", "request": request, "objectIndex": page, "spatialIndex": page,
        })
        del files[original]
        reads.clear()
        manifest = read(current, "Manifest")
        self.assertEqual(read(manifest["schemaRef"], None), self.schema)
        candidates = read(manifest["objectIndex"], "IndexPage")["entries"]
        match, = [entry for entry in candidates if entry["key"] == "way/1"]
        self.assertEqual(read(match["block"], "Object"), ponds[0])
        self.assertEqual(reads, [current["path"], "exchange.schema.json", page["path"], first["block"]["path"]])
        self.assertNotIn(second["block"]["path"], reads)
        path = match["block"]["path"]
        files[path] = files[path].replace(b"way/1", b"way/9")
        with self.assertRaises(AssertionError):
            read(match["block"], "Object")
        del files[path]
        with self.assertRaises(KeyError):
            read(match["block"], "Object")

    def test_examples_match_their_delivery_and_frames(self):
        self.check_payload("Configuration", self.configuration)
        profiles = ROOT / "Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation"
        for request, result, profile in (
            (self.building, self.live, "manhattan_showcase_v1"),
            (self.area, self.saved, "kazan_territory_v1"),
        ):
            self.check_complete(request, result, streaming=request is self.building)
            self.assertIn(request["rules"], self.configuration["rules"])
            for role, name in request["sources"].items():
                source = self.configuration["sources"][name]
                self.assertEqual(source["kind"], role)
                if "frame" in source:
                    self.assertEqual(source["frame"], request["frame"])
            for priority in self.configuration["rules"][request["rules"]]["priority"].values():
                self.assertTrue(set(priority) <= request["sources"].keys())
            grid = json.loads((profiles / f"{profile}.compile.json").read_text(encoding="utf-8"))["grid"]
            self.assertEqual(request["frame"], {"xy": grid["canonical_crs"], "z": grid["vertical_datum"], "unit": "m"})
            if "grid" in request:
                self.assertEqual(request["grid"], {
                    "origin": grid["origin"], "spacing": grid["sample_spacing"],
                    "cellQuads": grid["cell_quads"], "halo": grid["halo_samples"],
                })

    def test_geographic_input_and_projected_output(self):
        self.assertNotIn("objectId", self.area)
        bounds = self.area["bounds"]
        for axis, limit in (("lat", 90), ("lon", 180)):
            with self.subTest(axis=axis):
                for key, value in (("min", -limit - 1), ("max", limit + 1)):
                    invalid = {**bounds, key + axis: value}
                    self.check_payload("Request", {**self.area, "bounds": invalid}, valid=False)
                for maximum in (bounds["min" + axis], bounds["min" + axis] - 1):
                    with self.assertRaisesRegex(AssertionError, "invalid bounds"):
                        self.check_request({**self.area, "bounds": {**bounds, "max" + axis: maximum}})
        self.check_payload("Request", {**self.area, "bounds": [380090, 6184190, 380220, 6184220]}, valid=False)
        self.check_payload("Request", {**self.building, "objectId": "250440683"}, valid=False)
        self.check_payload("Request", {**self.area, "scope": {"type": "administrativeRelation"}}, valid=False)
        self.check_payload("Tile", {"cell": [0, 0], "lod": 5}, valid=False)

    def test_bounded_source_completion_and_missing_member(self):
        self.check_payload("Rules", {**self.rules, "maxFetchRequests": -1}, valid=False)
        self.check_payload("Rules", {**self.rules, "priority": {"terrain": ["ground", "ground"]}}, valid=False)
        gap = {"objectId": "relation/20", "missingId": "way/11", "reason": "missingMember"}
        partial = {"requestId": "pond", "status": "partial", "reused": False, "diagnostics": [], "coverageGaps": [gap]}
        self.check_payload("Result", partial)
        self.check_payload("Result", {**partial, "snapshot": "world/bad.json"}, valid=False)
        self.check_payload("Result", {**self.saved, "coverageGaps": [gap]}, valid=False)

    def test_survey_update_targets_the_observed_contact(self):
        request = {
            **self.area, "requestId": "area-2", "baseRevision": self.saved["revision"], "measure": True,
            "sources": {**self.area["sources"], "survey": "entrance-check"},
            "observations": [{
                "id": "point-7", "source": "survey", "targetId": "way/9", "occurrenceId": "door-9", "property": "approachZ",
                "field": "/contact/2", "position": [380690, 6184200, 100.04],
                "area": [380689, 6184199, 380691, 6184201], "maxAdjustmentM": 0.05,
            }],
        }
        updated = {
            **self.saved, "requestId": "area-2", "revision": "k2", "snapshot": "world/k2/manifest.json",
            "work": {
                "partition": "grid", "scanned": 10000, "rebuilt": 3, "reused": 9997, "removed": 0,
                "elapsedMs": 500, "peakWorkingBytes": 8388608, "cacheBytes": 524288, "writtenBytes": 65536,
                "definitionCount": 150, "placementBytes": 1048576, "geometryBytes": 4194304,
            },
        }
        self.check_complete(request, updated, streaming=False)
        self.check_payload("Request", {**request, "sources": self.area["sources"]}, valid=False)
        observed, = request["observations"]
        self.check_payload("Observation", {k: v for k, v in observed.items() if k != "occurrenceId"}, valid=False)
        event = {
            "requestId": "area-2", "objectId": "way/9", "action": "adjusted",
            "field": "/contact/2", "relatedId": "point-7", "source": "survey",
            "beforeM": 100, "afterM": 100.04, "reason": "surveyWithinLimit", "solver": "surface-fit",
        }
        self.check_payload("Decision", event)
        for field in ("beforeM", "afterM", "solver", "relatedId"):
            self.check_payload("Decision", {key: v for key, v in event.items() if key != field}, valid=False)
        self.assertEqual(event["requestId"], request["requestId"])
        self.assertEqual(event["solver"], self.rules["solver"])
        self.assertEqual(event["objectId"], observed["targetId"])
        self.assertEqual(event["relatedId"], observed["id"])
        self.assertEqual(event["field"], observed["field"])
        self.assertEqual(event["source"], observed["source"])
        x, y, z = observed["position"]
        west, south, east, north = observed["area"]
        self.assertTrue(west <= x <= east and south <= y <= north)
        limit = min(observed["maxAdjustmentM"], self.rules["maxAdjustmentM"],
                    self.rules["adjustmentLimitsM"][observed["property"]])
        tolerance = self.rules["toleranceM"][observed["property"]]
        displacement = abs(event["afterM"] - event["beforeM"])
        residual = abs(event["afterM"] - z)
        self.assertGreater(displacement, tolerance)
        self.assertLessEqual(displacement, limit)
        self.assertLessEqual(residual, tolerance)
        self.assertEqual(residual, 0)
        self.assertAlmostEqual(100.15 - event["afterM"], 0.11)

        # Even the closest permitted elevation misses the higher survey point.
        minimum_residual = 100.08 - (event["beforeM"] + limit)
        self.assertAlmostEqual(minimum_residual, 0.03)
        self.assertGreater(minimum_residual, tolerance)
        self.assertAlmostEqual(100.15 - event["beforeM"], 0.15)

    def test_component_fit_and_material_override(self):
        contour = {"outer": [[0, 0], [1, 0], [1, 2], [0, 2], [0, 0]], "holes": []}
        opening = {
            "occurrenceId": "door", "wallId": "wall", "cutout": contour, "sillZ": 0.15,
            "outerWH": [0.98, 1.99], "clearWH": [0.9, 1.9], "inset": 0, "frameDepth": 0.12,
        }
        self.check_payload("Opening", opening)
        self.check_payload("Opening", {k: v for k, v in opening.items() if k != "frameDepth"}, valid=False)
        material = {
            "id": "oak", "sourceTags": {"material": "wood"}, "basis": "mapped",
            "evidence": [{"source": "osm", "sourceId": "way/1", "revision": "2026-08-31", "method": "mapped"}],
            "styleRevision": "oak-a", "texture": "oak-grain", "scaleM": [0.5, 1.0],
        }
        placement = {
            "id": "w1", "partId": "p", "definitionId": "window",
            "pose": {"origin": [1, 2, 3], "yawDeg": 30}, "materialOverrides": {"frame": material},
        }
        self.check_payload("Placement", placement)
        del material["scaleM"]
        self.check_payload("Placement", placement, valid=False)

    def test_vertical_crossing_clearance(self):
        crossing = {"otherId": "water", "relation": "above"}
        self.check_payload("Crossing", crossing, valid=False)
        self.check_payload("Crossing", {**crossing, "clearanceM": 3})
        self.check_payload("Crossing", {**crossing, "relation": "atGrade", "clearanceM": 3}, valid=False)

    def test_neighbor_samples_include_halos(self):
        grid = self.area["grid"]
        nx, ny = grid["cellQuads"]
        width, height = (n + 1 + 2 * grid["halo"] for n in (nx, ny))

        def check(samples):
            nodes = {}
            for sample in samples:
                self.check_payload("Samples", sample)
                x, y = sample["cell"]
                self.assertEqual(len(sample["rows"]), height)
                for j, row in enumerate(sample["rows"]):
                    self.assertEqual(len(row), width)
                    for i, z in enumerate(row):
                        self.assertIsNotNone(z)
                        node = (x * nx + i - grid["halo"], y * ny + j - grid["halo"])
                        self.assertAlmostEqual(nodes.setdefault(node, z), z,
                                               delta=self.rules["toleranceM"]["sharedEdges"])
            return nodes

        pair = [{"cell": [x, 0], "rows": [[x * nx + i + j for i in range(width)] for j in range(height)]}
                for x in (0, 1)]
        self.assertEqual(check(pair), check(reversed(pair)))
        for value in (None, 0):
            changed = deepcopy(pair)
            changed[1]["rows"][1][0] = value
            with self.assertRaises(AssertionError):
                check(changed)
        pair[0]["rows"].pop()
        with self.assertRaises(AssertionError):
            check(pair)

    def test_mixed_detail_and_cache_hit_accounting(self):
        west = {"cell": [0, 0], "lod": 4}
        east = {"cell": [1, 0], "lod": 2}
        self.check_request({**self.area, "tiles": [west, east]})
        with self.assertRaisesRegex(AssertionError, "duplicate cell"):
            self.check_request({**self.area, "tiles": [west, {**west, "lod": 2}]})
        self.check_payload("Request", {**self.area, "tiles": [west, west]}, valid=False)
        work = {
            "scanned": 5, "rebuilt": 0, "reused": 5, "removed": 0, "partition": "grid",
            "elapsedMs": 1, "peakWorkingBytes": 1024, "cacheBytes": 512, "writtenBytes": 0,
            "definitionCount": 1, "placementBytes": 100, "geometryBytes": 200,
        }
        hit = {**self.saved, "reused": True, "work": work}
        self.check_payload("Result", hit)
        work["rebuilt"] = 1
        self.check_payload("Result", hit, valid=False)
