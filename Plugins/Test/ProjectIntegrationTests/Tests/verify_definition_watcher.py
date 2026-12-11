"""Drive the real editor notifications in a disposable copy with the definition inventory."""
import copy
import hashlib
import json
import os
import time
import traceback
from pathlib import Path

import unreal as ue


def scenario():
    repo = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
    if repo != Path(os.environ["PROJECT_DISPOSABLE_DEFINITION_ROOT"]).resolve() or (repo / ".git").exists():
        raise RuntimeError("Watcher acceptance requires the explicitly selected disposable copy")
    rows = json.loads(Path(os.environ["PROJECT_DEFINITION_EXPECTED"]).read_bytes())
    cap, = [r for r in rows if r["id"] == "Cap"]
    control, = [r for r in rows if r["id"] == "Cigarette"]
    source = repo / cap["source_path"]
    original_bytes = source.read_bytes()
    original = json.loads(original_bytes)
    package = repo / cap["artifact_path"]
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    assert level.load_level("/Engine/Maps/Entry")
    def place(row, x, label):
        actor = actors.spawn_actor_from_object(ue.load_asset(row["package_name"]), ue.Vector(x, 0, 100))
        assert actor
        actor.set_actor_label(label)
        actor.set_folder_path("DefinitionAcceptance")
        return actor
    pair = [place(cap, x, "AcceptanceCap" + str(x)) for x in (100, 400)]
    other = place(control, 700, "AcceptanceControl")
    def placement(a):
        return (a.get_actor_transform().export_text(), a.get_actor_label(), str(a.get_folder_path()), a.get_level().get_path_name())
    def revision(a):
        host = a if hasattr(a, "get_hosted_applied_content_hash") else a.get_component_by_class(ue.ObjectDefinitionHostComponent)
        return host.get_hosted_applied_content_hash()
    expected = [placement(a) for a in pair]
    original_revision = [revision(a) for a in pair]
    unrelated = (placement(other), revision(other))
    digest = lambda: hashlib.sha256(package.read_bytes()).hexdigest()
    initial = digest()
    def edit(value, structural=False):
        doc = copy.deepcopy(original)
        doc["sections"]["item"]["weight"] += value
        if structural:
            doc["meshes"].append(dict(doc["meshes"][0], id="second"))
        source.write_text(json.dumps(doc), encoding="utf-8")
    press = ue.ProjectDefinitionAcceptanceLibrary.click_notification_button
    edit(0.61)
    while not press("Dismiss"):
        yield
    yield 2
    assert digest() == initial and [revision(a) for a in pair] == original_revision
    yield "dismiss"
    # Dismiss suppresses repeat notifications until a new file enters the pending set.
    source.write_bytes(original_bytes)
    watcher = ue.get_editor_subsystem(ue.DefinitionGeneratorEditorSubsystem)
    while watcher.get_out_of_date_count("Object"):
        yield
    edit(0.62)
    while not press("Regenerate"):
        yield
    while not press("Cancel"):
        yield
    yield 6
    assert digest() != initial and [revision(a) for a in pair] == original_revision
    yield "cancel"
    edit(0.63)
    while not press("Regenerate"):
        yield
    while not press("Apply Now"):
        yield
    new_revision = ue.load_asset(cap["package_name"]).get_editor_property("definition_content_hash")
    assert new_revision != original_revision[0]
    assert [revision(a) for a in pair] == [new_revision] * 2 and [placement(a) for a in pair] == expected
    yield "apply_now"
    edit(0.64, structural=True)
    while not press("Regenerate"):
        yield
    yield 7
    current = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
    for old, state in zip(pair, expected):
        replacement = current[state[1]]
        assert old not in current.values() and old != replacement, "Old actor still placed"
        assert placement(replacement) == state, (placement(replacement), state)
        assert revision(replacement) == ue.load_asset(cap["package_name"]).get_editor_property("definition_content_hash")
    assert (placement(other), revision(other)) == unrelated
    yield "automatic_replacement"
    for row in [next(r for r in rows if r["type"] == t) for t in ("Dialogue", "Audio")]:
        doc = json.loads((repo / row["source_path"]).read_bytes())
        doc["$schema"] = os.path.relpath(repo / row["schema_path"], source.parent).replace(os.sep, "/")
        doc["id"] += "_Acceptance"
        fixture = source.with_name("Conversation.json" if row["type"] == "Dialogue" else "Playback.json")
        assert not fixture.exists()
        fixture.write_text(json.dumps(doc), encoding="utf-8")
        while watcher.get_out_of_date_count(row["type"]) != 1 or not press("Regenerate"):
            yield
        name = cap["package_name"].rsplit("/", 1)[0] + "/" + doc["id"]
        asset = ue.load_asset(name)
        assert asset and asset.get_class().get_path_name() == row["asset_class"]
        renamed = fixture.with_stem("Renamed" + fixture.stem)
        assert not renamed.exists()
        fixture.rename(renamed)
        while watcher.get_out_of_date_count(row["type"]) != 1 or not press("Regenerate"):
            yield
        assert ue.load_asset(name) == asset
        assert str(asset.get_editor_property("source_json_path")).endswith(renamed.name)
        yield "mixed_folder_" + row["type"]

    marker = "DefinitionAcceptanceReapplied"
    objects = [r for r in rows if r["type"] == "Object"]
    placed = {}
    for index, row in enumerate(objects):
        actor = place(row, 2000 + index * 500, "Acceptance_" + row["id"])
        placed[row["id"]] = placement(actor)
    for row in objects:
        path = repo / row["source_path"]
        doc = json.loads(path.read_bytes())
        assert marker not in doc.get("actorTags", [])
        doc.setdefault("actorTags", []).append(marker)
        path.write_text(json.dumps(doc), encoding="utf-8")
    while watcher.get_out_of_date_count("Object") != len(objects) or not press("Regenerate"):
        yield
    expected_revisions = {r["id"]: ue.load_asset(r["package_name"]).get_editor_property("definition_content_hash") for r in objects}
    yield 8
    current = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
    outcomes = {}
    for identity, state in placed.items():
        actor = current.get(state[1])
        outcomes[identity] = bool(actor and placement(actor) == state and marker in map(str, actor.tags)
                                  and revision(actor) == expected_revisions[identity])
    (output / "all-editor-hosts.json").write_text(json.dumps(outcomes, indent=2))
    assert all(outcomes.values()), [key for key, passed in outcomes.items() if not passed]
    yield "catalog_countdown"
    names = {identity: current[state[1]].get_name() for identity, state in placed.items()}
    level.editor_request_begin_play()
    editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
    while not editor.get_game_world():
        yield
    pie = editor.get_game_world()
    live = {a.get_name(): a for a in ue.GameplayStatics.get_all_actors_of_class(pie, ue.Actor)}
    pie_checks = {identity: name in live and marker in map(str, live[name].tags)
                  and revision(live[name]) == expected_revisions[identity] for identity, name in names.items()}
    (output / "all-pie-hosts.json").write_text(json.dumps(pie_checks, indent=2))
    level.editor_request_end_play()
    assert all(pie_checks.values()), [key for key, passed in pie_checks.items() if not passed]
    yield "catalog_pie"
    yield 2


output = Path(os.environ["PROJECT_DEFINITION_EVIDENCE"])
output.mkdir(parents=True, exist_ok=True)
steps = []
actions = scenario()
deadline = time.monotonic() + 100
resume = 0
busy = False

def tick(delta):
    global deadline, resume, busy
    if busy:
        return
    try:
        now = time.monotonic()
        if now < resume:
            return
        if now > deadline:
            raise TimeoutError("No progress after " + repr(steps))
        busy = True
        try:
            progress = next(actions)
        finally:
            busy = False
        if isinstance(progress, str):
            steps.append(progress)
            deadline = now + 60
        elif isinstance(progress, (int, float)):
            resume = now + progress
        else:
            return
        (output / "steps.json").write_text(json.dumps(steps))
        return
    except StopIteration:
        (output / "pass.json").write_text(json.dumps(steps))
    except Exception:
        (output / "failure.txt").write_text(traceback.format_exc())
    ue.unregister_slate_post_tick_callback(handle)
    ue.SystemLibrary.quit_editor()

handle = ue.register_slate_post_tick_callback(tick)
