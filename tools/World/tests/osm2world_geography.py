"""Geographic checks for the two OSM2World examples, independent of live OSM services."""

import math
from copy import deepcopy
from functools import lru_cache
from pathlib import Path

from World.ExecutionEnvironment.api import ExecutionEnvironmentError, transform_points
from World.ExecutionEnvironment.geometry.affine import measure_affine_cover


# OSM way 250440683 v1, in ring order from node 2568823399. Longitude first.
SOURCE = [[-73.9193112, 40.7057758], [-73.9191637, 40.7056879],
          [-73.9191245, 40.7057260], [-73.9192720, 40.7058139]]


@lru_cache(maxsize=1)
def projected_outline(crs):
    points = transform_points(Path(__file__).resolve().parents[3], SOURCE, "EPSG:4326", crs)
    return [[round(x, 2), round(y, 2)] for x, y in points + points[:1]]


def intersects_bounds(bounds):
    # Separating axes for the convex source quadrilateral and WGS84 box.
    box = [(bounds[x], bounds[y]) for x in ("minlon", "maxlon") for y in ("minlat", "maxlat")]
    normals = [(a[1] - b[1], b[0] - a[0]) for a, b in zip(SOURCE, SOURCE[1:] + SOURCE[:1])]
    for u, v in normals + [(0, 1), (1, 0)]:
        site = [u * x + v * y for x, y in SOURCE]
        query = [u * x + v * y for x, y in box]
        if max(site) < min(query) or max(query) < min(site):
            return False
    return True


class GeographicExampleChecks:
    def check_site(self, request, building):
        self.assertTrue(intersects_bounds(request["bounds"]), "outside request bounds")
        outline = projected_outline(request["frame"]["xy"])
        self.assertEqual(building["outline"], {"outer": outline, "holes": []})
        evidence = building["provenance"]
        for path in ("/outline", "/parts/0/topHeight", "/parts/0/footprint"):
            self.assertIn(path, evidence)
            record, = evidence[path]
            self.assertEqual((record["source"], record["sourceId"]), ("osm", "way/250440683"), "source mismatch")
            self.assertEqual(record["method"], "inferred" if path.endswith("footprint") else "mapped")
        self.assertEqual(building["tags"]["height"], "7.5")
        self.assertNotIn("building:levels", building["tags"])
        part, = building["parts"]
        self.assertEqual(part["topHeight"], float(building["tags"]["height"]))
        fit, = evidence["/parts/0/footprint"]
        self.assertEqual(fit["rule"], "inscribed-rectangle")
        inset = fit["parameters"]["insetM"]
        self.assertEqual(inset, 0.03)
        a, b, _, d, _ = outline
        width = math.dist(a, b)
        ux, uy = ((q - p) / width for p, q in zip(a, b))
        depth = (d[1] - a[1]) * ux - (d[0] - a[0]) * uy
        local = [(inset, inset), (width-inset, inset), (width-inset, depth-inset), (inset, depth-inset)]
        ring = part["footprint"]["outer"]
        self.assertEqual(len(ring), 5)
        for actual, (x, y) in zip(ring, local + local[:1]):
            expected = (a[0] + ux*x - uy*y, a[1] + uy*x + ux*y)
            self.assertLess(math.dist(actual, expected), 1e-7, "incorrect fitted corner")

    def test_building_selection_and_source_evidence(self):
        for bounds in (dict(minlon=1, maxlon=2), dict(minlat=40.7058, maxlat=40.70581,
                                                      minlon=-73.91918, maxlon=-73.91917)):
            request = {**self.building, "bounds": {**self.building["bounds"], **bounds}}
            with self.assertRaisesRegex(AssertionError, "outside request bounds"):
                self.check_building_stream(request, [self.batch])
        # A query wholly inside the building has no source vertex in the box.
        interior = dict(minlat=40.70574, maxlat=40.70575, minlon=-73.91923, maxlon=-73.91921)
        self.check_building_stream({**self.building, "bounds": interior}, [self.batch])
        for path, key, value in (("/outline", "sourceId", "way/99"), ("/parts/0/footprint", "method", "mapped")):
            batch = deepcopy(self.batch)
            batch["objects"][1]["provenance"][path][0][key] = value
            with self.assertRaises(AssertionError):
                self.check_building_stream(self.building, [batch])

    def test_municipal_selection_is_optional(self):
        self.assertEqual(self.area["boundaryId"], "relation/367666")
        bounds = self.area["bounds"]
        # Extent of the municipal relation, distinct from the place polygon.
        self.assertTrue(bounds["minlon"] <= 48.8205846 < 49.3812469 <= bounds["maxlon"])
        self.assertTrue(bounds["minlat"] <= 55.6031357 < 55.9382194 <= bounds["maxlat"])
        self.check_request({k: v for k, v in self.area.items() if k != "boundaryId"})
        self.check_payload("Request", {**self.area, "boundaryId": "way/1"}, valid=False)
        polygon = {"outer": [[0, 0], [4, 0], [4, 4], [0, 4], [0, 0]],
                   "holes": [[[1, 1], [1, 2], [2, 2], [2, 1], [1, 1]]]}
        batch = {"sequence": 0, "objects": [], "definitions": [], "boundary": [polygon]}
        self.check_payload("Batch", batch)
        self.check_payload("Batch", {**batch, "sequence": 1}, valid=False)
        self.check_payload("Batch", {**batch, "boundary": []}, valid=False)

    def check_approach(self, surface, contact, yaw_deg, bay_width):
        # The ALIS fitter reserves the full entrance bay for four 0.65 m tread depths.
        x, y, z = contact
        angle = math.radians(yaw_deg)
        ux, uy = math.cos(angle), math.sin(angle)
        half = bay_width / 2
        depth = 4 * 0.65
        a, b, c, d = [[x + along * ux + outward * uy, y + along * uy - outward * ux, z]
                      for along, outward in ((-half, 0), (half, 0), (half, depth), (-half, depth))]
        terrain = [[surface["vertices"][i] for i in face] for face in surface["triangles"]]
        try:
            measure_affine_cover(terrain, [[a, b, c], [a, c, d]])
        except ExecutionEnvironmentError as exc:
            self.fail(f"invalid entrance approach coverage: {exc}")

    def test_short_rotated_entrance_approach(self):
        batch = deepcopy(self.batch)
        terrain, building = batch["objects"]
        vertices = terrain["vertices"]
        # Move the near edge of the 12 m pad from 3 m to 0.1 m outside the facade.
        for near, far in ((0, 3), (1, 2)):
            vertices[near] = [a + (b - a) * 2.9 / 12 for a, b in zip(vertices[near], vertices[far])]
        xs, ys, _ = zip(*vertices)
        terrain["bounds"] = [min(xs), min(ys), max(xs), max(ys)]
        self.check_contact(terrain, building["openings"][0]["contact"])
        self.check_support(building, {terrain["id"]: terrain})
        with self.assertRaisesRegex(AssertionError, "entrance approach"):
            self.check_building_stream(self.building, [batch])

    def check_support(self, building, objects):
        self.assertTrue(building.get("supportIds"), "missing supporting terrain")
        reference = []
        for key in building["supportIds"]:
            self.assertIn(key, objects)
            surface = objects[key]
            self.assertEqual((surface["kind"], surface["surface"]), ("terrain", "ground"))
            self.assertIn("/vertices", surface["provenance"])
            for triangle in surface["triangles"]:
                self.assertLess(max(triangle), len(surface["vertices"]))
                reference.append([surface["vertices"][i] for i in triangle])

        # The fixture has one rectangular bearing plane. Cover both halves, including interiors.
        part, = building["parts"]
        self.assertFalse(part["footprint"]["holes"])
        a, b, c, d, end = [[*xy, building["supportZ"]] for xy in part["footprint"]["outer"]]
        self.assertEqual(a, end)
        try:
            cover = measure_affine_cover(reference, [[a, b, c], [a, c, d]])
        except ExecutionEnvironmentError as exc:
            self.fail(f"invalid foundation coverage: {exc}")
        self.assertLessEqual(cover["maximum_height_error_upper_m"], self.rules["toleranceM"]["foundationSupport"])
