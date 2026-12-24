"""Verify the standalone character capture that belongs to this invocation."""
import csv
import json
import math
import re
from pathlib import Path
import sys
from collections import Counter
from itertools import groupby


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def require_image(path):
    with path.open("rb") as stream:
        require(stream.read(8) == b"\x89PNG\r\n\x1a\n", path)
        stream.seek(-12, 2)
        require(stream.read() == b"\0\0\0\0IEND\xaeB\x60\x82", path)


def position(value):
    # FVector compact strings omit zero axes.
    axes = dict(re.findall(r"([XYZ])=([-+0-9.eE]+)", value))
    require(axes and "nan" not in value.lower() and "inf" not in value.lower(), "Missing position")
    return [float(axes.get(axis, 0)) for axis in "XYZ"]


def verify_evaluation(row):
    # Standalone latent commands sample after animation in the same game frame.
    frame = row["frame"]
    require(type(frame) is int and frame > 0 and frame == row["evalFrame"] == row["copyFrame"]
            and row["sourceRevision"] == row["finalRevision"], f"Stale or future evaluation at frame {frame}")


def verify_pose(row, expected_mode):
    verify_evaluation(row)
    frame = row["frame"]
    require(row["validPose"] and row["targetValid"] and row["handsValid"]
            and row["evaluatedMode"] == expected_mode
            and row["initFrame"] < frame == row["targetFrame"], f"Invalid pose at frame {frame}")
    require(math.dist(position(row["expectedEye"]), position(row["camPos"])) <= .1
            and math.dist(position(row["desiredNeckWorld"]), position(row["consumedTargetWorld"])) <= .1,
            f"Wrong camera or consumed target at frame {frame}")
    require(all(math.isfinite(row[f"{bone}_dist"]) for bone in
                ("head", "neck_01", "spine_05", "spine_03", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r")),
            f"Missing anatomy at frame {frame}")
    require(all(math.isfinite(row[side + metric]) for side in "lr" for metric in
                ("PalmDeg", "FingerDeg", "WristDeg", "ReachCm", "WorldFlexDeg", "LocalFlexDeg")),
            f"Missing arm directions at frame {frame}")


def verify_contact_profile(stats, world):
    free, blocked, skipped = (stats[key] for key in ("freePoses", "contactPoses", "skippedPoses"))
    require(all(type(stats[key]) is int and stats[key] >= 0 for key in
                ("poses", "freePoses", "contactPoses", "skippedPoses", "sweeps", "maxSweeps", "visitedBones",
                 "stanceSweeps", "maxStanceSweeps", "stanceOverlaps", "stancePenetrations", "supportQueries"))
            and free + blocked + skipped == stats["poses"] and blocked > 0 and (free > 0 or not world)
            and stats["initialOverlaps"] == stats["unresolved"] == stats["missingArms"] == 0,
            "Incomplete or unresolved arm contact")
    if world:
        require(0 < stats["maxStanceSweeps"] <= 33
                and stats["supportQueries"] <= 36 * min(free + blocked, stats["stanceOverlaps"])
                and 0 < stats["stanceOverlaps"] <= stats["poses"]
                and stats["maxStanceSweeps"] <= stats["stanceSweeps"]
                <= min(free + blocked, stats["stanceOverlaps"]) * stats["maxStanceSweeps"],
                "Invalid stance query costs")
    else:
        require(all(stats[key] == 0 for key in ("stanceSweeps", "maxStanceSweeps", "stanceOverlaps",
                                                 "stancePenetrations", "supportQueries")), "Owner queried stance")
    require((stats["visitedBones"] > 0 or not world) and 0 < stats["maxSweeps"] <= 16
            and stats["maxSweeps"] <= stats["sweeps"] <= (free + blocked) * stats["maxSweeps"]
            and all(math.isfinite(stats[key]) and stats[key] > 0 for key in ("contactUs", "peakUs"))
            and math.isfinite(stats["freeUs"]) and (stats["freeUs"] > 0 if free else stats["freeUs"] == 0),
            "Invalid contact costs")


def verify_garment(row):
    center, lower = row["pixels"], row["lowerPixels"]
    shirt, garment = row["lowerShirt"], row["lowerGarment"]
    require(center > 0 and lower > 0 and 0 <= shirt <= center and 0 <= garment <= lower and
            (shirt >= center * .015 or garment >= lower * .05), "Missing owner garment")


def owner_fit(row, *, behind_eye=False):
    source, copied = row["sourceNeckChainDist"], row["correctedNeckChainDist"]
    attachment = row["upperAttachmentErrorCm"]
    gap = row["openingBottomGapCm"]
    require(all(math.isfinite(x) for x in (source, copied, attachment, gap))
            and min(source, copied) > 0 and attachment >= 0
            and abs(abs(source - copied) - row["correctedNeckChainErrorDist"]) < .001,
            "Missing or inconsistent neck measurements")
    return ((gap >= 6 or behind_eye) and attachment <= .1 and abs(source - copied) <= 4
            and min(row[key + "_dist"] for key in ("spine_05", "upperarm_l", "upperarm_r")) >= 12)


MATRIX = ("Idle Sprint SprintStop Jump JumpFall JumpLand RunJump RunJumpFall RunJumpLand "
          "Crouch CrouchRun Uncrouch StrafeL StrafeR").split()
SPRINT_LOOP = "SprintForwardA SprintStopA SprintForwardB SprintStopB".split()
OWNER_SHOTS = "Idle Walk Run Sprint Brake Jump Land Left Right Crouch CrouchRun Recover Turn".split()

# Hero's Dense sprint loop bank also contains the incoming gait transitions.
HERO_SPRINT_BANK = "PSD_Dense_Stand_Sprint_Loops"
HERO_SPRINT_STARTS = {f"M_Neutral_Sprint_Start_{direction}_{side}foot"
                      for direction in ("F", "FL", "FR") for side in "LR"}
HERO_SPRINT_ASSETS = {f"M_Neutral_Sprint_Loop_{direction}" for direction in ("F", "FL", "FR")} | {
    f"M_Neutral_Transition_{gait}_to_Sprint_{side}foot" for gait in ("Walk", "Run") for side in "LR"
}


def verify_sprint(running):
    # Allow acceleration to finish in the start bank. Once the loop bank
    # takes over, every remaining at-speed sample must stay in that bank.
    in_loop = False
    for row in running:
        playing = row["playingSequence"]
        selected = row["motionAsset"]
        starting = selected in HERO_SPRINT_STARTS
        expected = "PSD_Dense_Stand_Sprint_Starts" if starting else HERO_SPRINT_BANK
        require(row["motionDatabase"] == expected, f"Wrong sprint bank at {row['frame']}")
        require(row["gait"] == 2 and (starting or selected in HERO_SPRINT_ASSETS)
                and (playing in HERO_SPRINT_STARTS or playing in HERO_SPRINT_ASSETS),
                f"Wrong sprint selection at {row['frame']}")
        if starting or playing in HERO_SPRINT_STARTS:
            require(not in_loop, f"Sprint restarted at {row['frame']}")
        else:
            in_loop = True
    verify_loop(running, "Sprint")


def verify_loop(moving, name):
    # The Dense loop database also indexes starts and incoming transitions.
    bank, prefix = f"PSD_Dense_Stand_{name}_Loops", f"M_Neutral_{name}_Loop_"
    settled = 0
    for sample in reversed(moving):
        if (sample["frame"] != moving[-1]["frame"] - settled or sample.get("playingLoop") is not True
                or sample["motionDatabase"] != bank
                or not all(sample[key].startswith(prefix) for key in ("motionAsset", "playingSequence"))):
            break
        settled += 1
    require(settled >= 2 and settled * 2 > len(moving), f"Missing sustained {name} loop playback")


def selection_reference(value):
    return isinstance(value, str) and value.strip().casefold() not in ("", "none", "null")


def same_landing_velocity(impact, previous):
    # The paired motion CSV writes both velocities to three decimal places.
    return previous < 0 and impact < 0 and math.isclose(impact, previous, rel_tol=0, abs_tol=.001)


def velocity(row):
    values = tuple(row["velocity" + axis] for axis in "XYZ")
    require(all(finite(v) for v in values) and type(row["grounded"]) is bool and type(row["falling"]) is bool
            and row["grounded"] != row["falling"], f"Invalid motion at frame {row['frame']}")
    return values


def matches_movement(row, name, yaw_key):
    x, y, z = velocity(row)
    require(finite(row[yaw_key]) and finite(row["speed"]) and type(row["crouched"]) is bool
            and math.isclose(math.hypot(x, y, z), row["speed"], abs_tol=.001),
            f"Inconsistent velocity at frame {row['frame']}")
    yaw = math.radians(row[yaw_key])
    forward = x * math.cos(yaw) + y * math.sin(yaw)
    right = -x * math.sin(yaw) + y * math.cos(yaw)
    planar = math.hypot(x, y)
    if row["crouched"] != (name in ("Crouch", "CrouchRun")):
        return False
    if name in ("Jump", "RunJump", "JumpFall", "RunJumpFall"):
        return (row["falling"] and (z < 0 if name.endswith("Fall") else z > 0)
                and (not name.startswith("Run") or forward >= 100))
    if not row["grounded"]:
        return False
    if name in ("Sprint", "SprintForwardA", "SprintForwardB"):
        return forward >= 600
    if name in ("Left", "StrafeL"):
        return right <= -100
    if name in ("Right", "StrafeR"):
        return right >= 100
    if name in ("Walk", "Run", "CrouchRun", "Turn"):
        return forward >= 100
    return planar < 1


def verify_playback(samples):
    previous = None
    recent = []
    for row in samples:
        time, length = row.get("playingTime"), row.get("playingLength")
        current = (row["playingSequence"], time)
        require(finite(time) and finite(length) and 0 <= time <= length and length > 0
                and finite(row.get("playingRate")) and row["playingRate"] > 0
                and finite(row.get("deltaSeconds")) and row["deltaSeconds"] > 0
                and type(row.get("motionContinuing")) is bool and type(row.get("playingLoop")) is bool,
                f"Invalid playback metadata at {row['frame']}")
        if previous and previous["frame"] + 1 == row["frame"]:
            if current[0] == previous["playingSequence"]:
                advance = time - previous["playingTime"]
                require(advance != 0, f"Frozen playback at {row['frame']}")
                if row["motionContinuing"]:
                    budget = max(row["deltaSeconds"], previous["deltaSeconds"]) * max(
                        row["playingRate"], previous["playingRate"])
                    if advance < 0 and row["playingLoop"]:
                        advance += length
                    require(0 < advance <= budget + 1e-5, f"Unexplained playback step at {row['frame']}")
        else:
            recent.clear()
        recent.append(current)
        if len(recent) > 4:
            recent.pop(0)
        require(len(recent) < 4 or recent[:2] != recent[2:], f"Alternating playback at {row['frame']}")
        previous = row


def verify_framing_selection(row):
    name = row["phaseName"]
    samples = row["selection"]
    end = row["frame"]
    require(len(samples) == row["views"] and samples
            and [s["frame"] for s in samples] == list(range(end - len(samples) + 1, end + 1)),
            f"Missing owner selection frames in {name}")
    for s in samples:
        require(all(selection_reference(s.get(k)) for k in ("motionAsset", "motionDatabase", "playingSequence"))
                and finite(s["motionWeight"]) and s["motionWeight"] > 0 and finite(s["speed"]),
                f"Invalid owner selection in {name} at {s['frame']}")
    verify_playback(samples)
    if name not in ("Walk", "Run", "Sprint"):
        return
    cap = row.get("speedCap")
    require(finite(cap), f"Invalid speed cap in {name}")
    moving = [s for s in samples if math.isclose(s["speed"], cap, abs_tol=1)]
    require(moving and moving[-1] == samples[-1] and all(s["gait"] == row["gait"] for s in moving),
            f"Missing settled owner gait in {name}")
    if name == "Sprint":
        verify_sprint(moving)
        return
    verify_loop(moving, name)


def verify_framing_movement(rows):
    for row in rows:
        name = row["phaseName"]
        require(matches_movement(row, name, "actorYaw"), f"Missed owner motion {name}")
        verify_framing_selection(row)
    by_name = {r["phaseName"]: r for r in rows}
    previous_cap = 0
    for gait, name in enumerate(("Walk", "Run", "Sprint")):
        row = by_name[name]
        cap = row.get("speedCap")
        require(type(row.get("gait")) is int and row["gait"] == gait and finite(cap) and cap > previous_cap
                and math.isclose(math.hypot(*velocity(row)[:2]), cap, abs_tol=1), f"Wrong owner gait or speed for {name}")
        previous_cap = cap
    jump, land = by_name["Jump"], by_name["Land"]
    descent = land["descent"]
    require(type(descent["frame"]) is int and jump["frame"] < descent["frame"] < land["frame"]
            and velocity(descent)[2] < 0 and descent["falling"], "Missing descent before landing")
    turn = math.remainder(rows[-1]["actorYaw"] - rows[0]["actorYaw"], 360)
    require(abs(turn) >= 100, "Missing owner turn")


def check_action(row, banks, clips):
    # Hero fixture naming belongs here, outside the runtime input adapter.
    databases = tuple("PSD_Dense_" + bank for bank in banks)
    sequences = tuple("M_Neutral_" + clip for clip in clips)
    require(row["motionDatabase"].startswith(databases)
            and all(row[k].startswith(sequences) for k in ("motionAsset", "playingSequence")),
            f"Wrong selection for {row['phaseName']} at {row['frame']}")


def verify_driver(rows):
    for row in rows:
        require(all(finite(row[key]) for key in ("driver_root_z", "driver_pelvis_z", "driver_head_z",
                                                "world_root_z", "world_pelvis_z", "world_head_z"))
                and math.isclose(row["world_head_z"], row["sourceHeadActorZ"], abs_tol=.01),
                f"Inconsistent driver or retarget at {row['frame']}")
        require(all(selection_reference(row.get(k)) for k in ("motionAsset", "motionDatabase", "playingSequence"))
                and finite(row.get("motionWeight")) and row["motionWeight"] > 0 and finite(row.get("sequence_head_z")),
                f"Invalid motion selection at {row['frame']}")
    verify_playback(rows)
    for phase, group in groupby(rows, lambda r: r["phaseName"]):
        samples = list(group)
        if phase.startswith(("Sprint_", "SprintForward")):
            running = [r for r in samples if matches_movement(r, "Sprint", "ctrlYaw")]
            verify_sprint(running)
        elif phase.startswith("SprintStop"):
            # The first stop update can still be blending out of the running bank.
            if samples[0]["motionDatabase"] == "PSD_Dense_Stand_Run_Loops":
                samples = samples[1:]
            idle = phase == "SprintStopFinalSettle" and samples and samples[0]["motionDatabase"] == "PSD_Dense_Stand_Idles"
            for index, row in enumerate(samples):
                if row["motionDatabase"] == "PSD_Dense_Stand_Idles":
                    require((idle or index >= 2) and row["speed"] == 0 and row["grounded"],
                            f"Idle before stopping in {phase}")
                    idle = True
                    check_action(row, ("Stand_Idles",), ("Stand_Idle_",))
                else:
                    require(not idle, f"Restarted stop after idle in {phase}")
                    check_action(row, ("Stand_Run_Stops", "Stand_Sprint_Stops"), ("Run_Stop_", "Sprint_Stop_"))
            require(len(samples) >= 2, f"Insufficient selection history for {phase}")
        elif phase.startswith(("Crouch_", "CrouchRun_")):
            require(len(samples) >= 2, f"Insufficient selection history for {phase}")
            for row in samples:
                if phase.startswith("CrouchRun_"):
                    check_action(row, ("Crouch_Walk_Starts", "Crouch_Walk_Loops"), ("Crouch_Start_", "Crouch_Loop_"))
                else:
                    check_action(row, ("Crouch_Idles",), ("Crouch_Idle_", "Transition_Stand_to_Crouch"))
    previous = None
    for index, row in enumerate(rows):
        if row["falling"]:
            check_action(row, ("Jumps",), ("Jump_F_Start_", "Jump_F_Off_", "Jump_B_Start_", "Jump_Loop_Fall"))
        landed = previous is not None and previous["falling"] and row["grounded"]
        impact = row["landVelocityZ"]
        require(row["justLanded"] is landed and finite(impact) and (impact < 0 if landed else impact == 0),
                f"Incorrect landing signal at {row['frame']}")
        if landed:
            require(index + 1 < len(rows), "No playback after touchdown")
            for sample in rows[index:index + 2]:
                check_action(sample, ("Stand_Idle_Lands_", "Stand_Run_Lands_"), ("Jump_F_Land_", "Jump_B_Land_"))
        if landed and row["evalFrame"] == previous["evalFrame"] + 1:
            require(same_landing_velocity(impact, previous["velocityZ"]),
                    f"Landing velocity differs from last airborne sample at {row['frame']}")
        previous = row


def verify_matrix_movement(rows, names, sprint):
    expected = [n + "_MaxDown" for n in (SPRINT_LOOP if sprint else MATRIX)]
    expected.append("SprintStopFinalSettle" if sprint else "Settle")
    require(names == expected and [name for name, _ in groupby(rows, lambda r: r["phaseName"])] == expected,
            "Wrong phase order")
    reached = set()
    flight = None
    for row in rows:
        phase = row["phaseName"]
        name = phase.removesuffix("_MaxDown")
        valid = matches_movement(row, name, "ctrlYaw")
        require(finite(row["reqPitch"]) and finite(row["camPitch"]), "Invalid pitch")
        valid = valid and abs(row["camPitch"] - row["reqPitch"]) < 1
        if valid:
            reached.add(phase)
        if "Jump" not in name:
            continue
        prefix = "RunJump" if name.startswith("Run") else "Jump"
        if prefix != flight:
            flight = prefix
            ascending = descending = landed = False
        if not ascending:
            ascending = valid and name == prefix
        elif row["grounded"]:
            require(descending, "Ground contact before descent")
            landed = True
        else:
            require(not landed, "Second flight before landing phase ended")
            descending |= valid and name.endswith("Fall")
    require(reached == set(names), f"Missing motion in {sorted(set(names) - reached)}")


def finite(value):
    return type(value) in (int, float) and math.isfinite(value)


def verify_skin(row, role, planes):
    lod, total, arms = (row[role + key] for key in ("skinLOD", "skinVertices", "armVertices"))
    require(all(type(n) is int for n in (lod, total, arms)) and lod >= 0 and 0 < arms <= total,
            f"Missing skin geometry for {role}")
    for plane in planes:
        prefix = plane + role
        count, arm_count, vertex = (row[prefix + key] for key in ("skinProjected", "armProjected", "skinVertex"))
        bone = row[prefix + "skinBone"]
        require(all(type(n) is int for n in (count, arm_count, vertex)) and vertex >= 0
                and 0 < arm_count <= min(arms, count) and count <= total and isinstance(bone, str)
                and bone not in ("", "None"), f"Invalid surface sample for {prefix}")
        skin, arm = row[prefix + "skinClearance"], row[prefix + "armClearance"]
        require(finite(skin) and finite(arm) and -.01 <= skin <= arm,
                f"Surface crossing {prefix} frame={row['frame']} bone={bone} vertex={vertex} skin={skin} arm={arm}")


def verify_contact_envelope(row):
    front, side = row["phase"] < 5, row["phase"] >= 1
    require(row["frontBlocked"] is front and row["sideBlocked"] is side, "Wrong blocker state")
    planes = []
    for active, prefix, key in ((front, "", "nearClearance"), (side, "side_", "sideClearance")):
        if active:
            require(finite(row[key]) and row[key] > 0, f"Unsafe camera {key} at frame {row['frame']}")
            planes.append(prefix)
    for role in ("world_", "local_"):
        verify_skin(row, role, planes)
        for arm in "lr":
            upper, lower, radius = (row[role + key + arm] for key in ("upperLength_", "lowerLength_", "radius_"))
            require(all(finite(v) and v > 0 for v in (upper, lower, radius)), "Invalid arm dimensions")
            expected = (upper + lower) / 7
            require(math.isclose(radius, expected, abs_tol=1e-5), "Inconsistent arm radius")
            for plane in planes:
                for joint in ("lowerarm_", "hand_"):
                    key = plane + role + joint + arm
                    # 0.1 mm accommodates sweep roundoff within the solver's 1 mm separation margin.
                    require(finite(row[key]) and row[key] >= expected - .01,
                            f"Joint sphere crossed {key} at frame {row['frame']}")


def verify_descent(rows):
    for row in rows:
        verify_contact_envelope(row)
        # At level pitch the lower plane extends behind the viewer. Both endpoints
        # must clear the same plane, so the entire segment stays out of view.
        rear = row["camPitch"] == 0 and all(position(row[key])[0] <= -6
                                           for key in ("head_camLocal", "neck_01_camLocal"))
        require(owner_fit(row, behind_eye=rear), f"Owner framing lost at wall on frame {row['frame']}")
    require([phase for phase, _ in groupby(rows, lambda r: r["phase"])] == list(range(6))
            and all(a["frame"] < b["frame"] for a, b in zip(rows, rows[1:])), "Unordered contact samples")
    transitions = ((r["crouched"], r["fov"], r["underRoof"]) for r in rows if r["phase"] == 2)
    lenses = [state for state, _ in groupby(transitions)]
    require(lenses == [(True, 90, False), (True, 105, False), (False, 105, False), (False, 90, False),
                       (True, 90, False), (True, 105, True)], "Missing lens change during transition")
    covered = [row for row in rows if row["underRoof"]]
    require(all(row["phase"] in (2, 3) and row["crouched"] and finite(row["ceilingClearance"])
                and row["ceilingClearance"] > 0 for row in covered), "Unsafe lintel clearance")
    require(any(row["phase"] == 2 and row["sweepHit"] and finite(row["freeCeilingClearance"])
                and row["freeCeilingClearance"] < 0 for row in covered), "Missing obstructed descent")
    require(all(row["underRoof"] for row in rows if row["phase"] == 3)
            and any(not row["crouched"] for row in rows if row["phase"] == 4), "Missing blocked stand or recovery")


def verify_motion(directory):
    with (directory / "timeline.csv").open(encoding="utf-8-sig") as stream:
        rows = list(csv.DictReader(stream))
    selection = [json.loads(line) for line in (directory / "selection.jsonl").read_text(encoding="utf-8-sig").splitlines()]
    require(len(selection) == len(rows), "Incomplete motion selection")
    verify_playback(selection)
    paired = {key: key for key in ("driver_root_z", "driver_pelvis_z", "driver_head_z",
                                   "world_root_z", "world_pelvis_z", "world_head_z", "landVelocityZ")}
    paired.update(sequence_head_z="sequenceHeadZ", sequence_pelvis_z="sequencePelvisZ", openingBottomGapCm="gap")
    for row, trace in zip(rows, selection):
        require(all(finite(trace.get(key)) and abs(trace[key] - float(row[column])) <= .001
                    for key, column in paired.items()) and abs(trace["deltaSeconds"] - float(row["dt"])) <= .000001
                and row["justLanded"] in ("0", "1") and trace.get("justLanded") is (row["justLanded"] == "1")
                and row["falling"] in ("0", "1"), f"Conflicting motion measurements at {row['frame']}")
        controls = trace.get("driverControls")
        require(isinstance(controls, list) and all(isinstance(c, dict) for c in controls), "Missing grounding controls")
        for node in ("AnimNode_FootPlacement", "AnimNode_LegIK"):
            matches = [c for c in controls if c.get("type") == node]
            require(len(matches) == 1 and all(finite(matches[0].get(k)) and 0 < matches[0][k] <= 1
                                              for k in ("alpha", "branchWeight")),
                    f"Invalid grounding control {node} at {row['frame']}")
        trace["phaseName"] = row["phase"]
        if row["falling"] == "1":
            check_action(trace, ("Jumps",), ("Jump_F_Start_", "Jump_F_Off_", "Jump_B_Start_", "Jump_Loop_Fall"))
        if trace["justLanded"]:
            check_action(trace, ("Stand_Idle_Lands_", "Stand_Run_Lands_"), ("Jump_F_Land_", "Jump_B_Land_"))
        require(trace["frame"] == int(row["frame"]) and row["sequence"] == trace["playingSequence"]
                and trace["gait"] == int(row["gait"])
                and all(selection_reference(trace[k]) for k in ("motionAsset", "motionDatabase"))
                and finite(trace["motionWeight"]) and trace["motionWeight"] > 0, f"Unpaired selection at {row['frame']}")
        stack = trace["blendStack"]
        require(isinstance(stack, list) and stack and stack[0]["asset"] == row["sequence"]
                and stack[0]["time"] == trace["playingTime"]
                and all(finite(p["blendIn"]) and finite(p["time"]) and type(p["profileBones"]) is int
                        and p["profileBones"] >= 0 and type(p["storedPose"]) is bool
                        and (p["storedPose"] or selection_reference(p["asset"])) for p in stack),
                f"Invalid animation stack at {row['frame']}")
    require(list(dict.fromkeys(r["phase"] for r in rows)) == ["level", "jump", "runJump", "sprint", "flat", "stairs"],
            "Incomplete comparison")
    last = -1
    for row in rows:
        frame = int(row["frame"])
        require(frame > last and frame == int(row["eval"]) and float(row["dt"]) > 0
                and all(math.isfinite(float(v)) for k, v in row.items() if k not in ("phase", "sequence")),
                f"Invalid motion sample {frame}")
        require(selection_reference(row["sequence"]), f"Missing playing sequence at {frame}")
        last = frame
        require_image(directory / f"owner_{frame}.png")
        if row["phase"] in ("level", "jump", "runJump", "sprint"):
            require_image(directory / f"world_{frame}.png")
        pitch = 0 if row["phase"] == "level" else -79
        distance = math.dist(*(tuple(float(row[f"{p}_{axis}"]) for axis in "xyz") for p in ("eye", "world_head")))
        require(abs(distance - float(row["eyeToWorld"])) < .01 and abs(float(row["pitch"]) - pitch) < 1
                and float(row["gap"]) >= 6, f"Wrong motion view at frame {frame}")
    for phase in ("level", "jump", "runJump", "sprint", "flat", "stairs"):
        part = [r for r in rows if r["phase"] == phase]
        require(int(part[-1]["frame"]) - int(part[0]["frame"]) + 1 == len(part), f"Missing frames in {phase}")
        if phase in ("level", "jump", "runJump"):
            drops = [i for i in range(1, len(part)) if part[i - 1]["falling"] == "1" and part[i]["falling"] == "0"]
            require(len(drops) == 1 and [i for i, r in enumerate(part) if r["justLanded"] == "1"] == drops
                    and same_landing_velocity(float(part[drops[0]]["landVelocityZ"]), float(part[drops[0] - 1]["vz"])),
                    "Incorrect touchdown")
            if phase == "runJump":
                require(max(float(r["speed"]) for r in part if r["falling"] == "1") >= 100
                        and float(part[-1]["speed"]) < 1, "Missing forward jump or stop")
            airborne = [float(r["vz"]) for r in part if r["falling"] == "1"]
            require(airborne and airborne[0] > 0 > airborne[-1] and part[-1]["falling"] == "0", "Incomplete jump")
        else:
            if phase == "sprint":
                verify_sprint([trace for r, trace in zip(rows, selection)
                               if r["phase"] == phase and float(r["speed"]) >= 600])
            minimum = 600 if phase == "sprint" else 450
            require(max(float(r["speed"]) for r in part) >= minimum and float(part[-1]["speed"]) < 1, "Missing run or stop")
    # Only an uninterrupted deceleration into the final stop can use stop clips.
    braking = set()
    for phase in ("flat", "stairs"):
        part = [r for r in rows if r["phase"] == phase]
        for previous, current in reversed(list(zip(part, part[1:]))):
            speed = float(current["speed"])
            if speed < 1:
                continue
            if speed >= float(previous["speed"]) or speed >= 450:
                break
            braking.add(current["frame"])
    treads = []
    for row, trace in zip(rows, selection):
        step = int(row["step"])
        require(step == -1 or (row["phase"] == "stairs" and 0 <= step < 8),
                f"Invalid tread {step} at {row['frame']}")
        if step >= 0 and row["falling"] == "0" and float(row["speed"]) > 0:
            require(not treads or step >= treads[-1], f"Reversed descent at {row['frame']}")
            treads.append(step)
        if row["phase"] in ("flat", "stairs") and float(row["speed"]) >= 1:
            require(trace["gait"] == 1, f"Wrong run gait at {row['frame']}")
            if row["frame"] in braking and trace["motionDatabase"].endswith("_Stops"):
                check_action(trace, ("Stand_Run_Stops", "Stand_Walk_Stops"), ("Run_Stop_", "Walk_Stop_"))
            else:
                check_action(trace, ("Stand_Run_Starts", "Stand_Run_Loops"),
                             ("Run_Start_", "Run_Loop_", "Transition_Walk_to_Run_", "Transition_Sprint_to_Run_"))
    for phase in ("flat", "stairs"):
        # Starts can persist at full speed. Require consecutive loop playback
        # at the end of a sustained run, before the terminal deceleration.
        run = []
        for row, trace in zip(rows, selection):
            if row["phase"] != phase or row["frame"] in braking:
                continue
            if float(row["speed"]) >= 450 or (run and float(row["speed"]) >= 1):
                run.append(trace)
        if len(run) >= 3:
            verify_loop(run[-2:], "Run")
    require(len(set(treads)) >= 5, "Missing grounded tread traversal")


def verify(root, capture, test):
    case = test.split(".")[-1]
    hitch = case == "BlockedStandHitch"
    if case == "JumpAndStairs":
        return verify_motion(root / f"{capture}_Motion")
    parity = {"CameraYawTimeline": "camera_yaw", "CleanPathIsolationMatrix": "clean_path"}
    if case in parity:
        prefix = "definition_" + parity[case]
        summary = read(root / f"{prefix}_summary_{capture}.json")
        with (root / f"{prefix}_timeline_{capture}.jsonl").open(encoding="utf-8-sig") as stream:
            rows = [json.loads(line) for line in stream]
        require(summary["RunId"] == capture and rows and all(r["RunId"] == capture for r in rows),
                "Wrong parity capture")
        require(len(rows) == len({r["Frame"] for r in rows}), "Duplicate parity frame")
        counts = Counter((r["Mode"] + "/" if "Mode" in r else "") + r["Phase"] for r in rows)
        require(len(counts) == len(summary["Phases"]) == (13 if case == "CameraYawTimeline" else 68)
                and counts == {p["Phase"]: p["Samples"] for p in summary["Phases"]}, "Parity coverage")
        return
    if ".ClipMatrix." not in test:
        report = read(root / f"{capture}_{case}.json")
        require(report["runId"] == capture and report["case"] == case, "Wrong capture")
        rows = [r for r in report["samples"] if "trial" not in r]
        shots = OWNER_SHOTS
        require({r["phase"] for r in rows} == set(range(len(shots) if case == "OwnerFraming" else 6)) and
                len(rows) == len({r["frame"] for r in rows}), "Incomplete probe phases")
        trials = [r for r in report["samples"] if "trial" in r]
        require([r["trial"] for r in trials] == (list(range(8)) if case == "BodyPresentation" else []),
                "Missing trial")
        count = {"BodyPresentation": 16, "ViewContact": 6, "BlockedStandHitch": 6, "PoseDirections": 1, "OwnerFraming": len(shots)}[case]
        require(report["images"] == [f"{capture}_{case}_{i}.png" for i in range(count)], "Image coverage")
        for image in report["images"]:
            require(image.startswith(f"{capture}_{case}_") and Path(image).name == image, image)
            require_image(root / image)
        if hitch or case in ("BodyPresentation", "ViewContact", "OwnerFraming"):
            for row in rows:
                verify_pose(row, 2)
        if hitch or case == "ViewContact":
            verify_descent(rows)
            if hitch:
                blocked = next(r for r in rows if r["phase"] == 3)
                require(blocked["underRoof"] and blocked["crouched"] and finite(blocked.get("dt"))
                        and blocked["dt"] > 0 and finite(blocked.get("blockedStandDelta"))
                        and math.isclose(blocked["blockedStandDelta"], .328, abs_tol=1e-6)
                        and sum("blockedStandDelta" in r for r in rows) == 1, "Missing blocked-stand hitch")
            verify_contact_profile(report["contactWorld"], True)
            verify_contact_profile(report["contactOwner"], False)
        for row in trials:
            raw = row["trial"] in (3, 7)
            gap = row["openingBottomGapCm"]
            require(math.isfinite(gap) and (gap < 0 if raw else gap >= 6), "Invalid opening control")
            if raw:
                verify_evaluation(row)
                require(not row["targetValid"], "Correction active during raw control")
            else:
                verify_pose(row, 2)
        if case == "OwnerFraming":
            require([r["phaseName"] for r in rows] == shots, "Wrong motion sequence")
            require(all(a["frame"] < b["frame"] for a, b in zip(rows, rows[1:])), "Unordered owner views")
            verify_framing_movement(rows)
            for row in rows:
                require(row["views"] > 0 and 0 < row["worstFrame"] <= row["frame"]
                        and all(math.isfinite(row[key]) and row[key] >= 6 for key in ("neckClearance", "cutClearance")),
                        "Incomplete owner framing measurements")
                verify_garment(row)
        if case == "PoseDirections":
            require(report["maxYaw"] > 1 and report["maxRawErrorCm"] <= .01, "Missing raw/yaw control")
            jump = [r for r in rows if r["phase"] == 5]
            require(any(r["falling"] for r in jump) and not jump[-1]["falling"], "Missing jump or landing")
            for row in rows:
                verify_evaluation(row)
            for phase in (1, 2, 3, 5):
                steady = [r for r in rows if r["phase"] == phase and r["time"] > .15]
                require(steady, "Missing steady pose")
                for row in steady:
                    verify_pose(row, 0 if phase == 1 else 2)
        return
    sprint = case == "SprintStopOnly"
    scenario = "SprintStopOnly" if sprint else "FullMatrix"
    mode = {"Baseline": "Disabled", "FilterV1": "TransitionGuard", "SprintStopOnly": "Default"}.get(case, case)
    run = f"{capture}_D_LocalCorrected_{scenario}_{mode}"
    summary = read(root / f"{run}_clip_matrix_summary.json")
    require(summary["runId"] == run and summary["scenario"] == scenario, "Wrong matrix")
    expected_mode = {"Default": 2, "Disabled": 0, "TransitionGuard": 1, "AngleClamp": 2, "ChainIK": 3}[mode]
    phases = summary["phases"]
    names = [p["name"] for p in phases]
    require(len(names) == len(set(names)) == (5 if sprint else 15), "Phase coverage")
    require(all(p["samples"] > 0 for p in phases), "Empty phase")
    for stem in (f"{capture}_mesh_identity", f"{run}_mesh_identity_end"):
        identity = read(root / f"{stem}.json")
        require(identity["runId"] == stem.split("_mesh_identity")[0], "Wrong mesh capture")
        meshes = [m for m in identity["meshes"] if m["asset"] != "null"]
        for role in ("WorldBody", "LocalBody", "Head"):
            require(sum(m["role"] == role for m in meshes) == 1, f"Missing or duplicate {role}")
        roles = {m["role"]: m["name"] for m in meshes}
        require(identity["copyPoseSource"] == roles["WorldBody"] and
                roles["LocalBody"] == summary["ownerMesh"], "Incorrect mesh binding")
    with (root / f"{run}_clip_matrix_timeline.jsonl").open(encoding="utf-8-sig") as stream:
        rows = [json.loads(line) for line in stream]
    require(len(rows) == summary["totalSamples"] == len({row["frame"] for row in rows}), "Frame coverage")
    counts = Counter(row["phaseName"] for row in rows)
    require(counts == {p["name"]: p["samples"] for p in phases}, "Timeline counts")
    required = {"SprintStopA_MaxDown", "SprintStopB_MaxDown", "SprintStopFinalSettle"} if sprint else set(names)
    if not sprint:
        require({"SprintStop_MaxDown", "RunJumpLand_MaxDown", "CrouchRun_MaxDown"} <= required,
                "Missing stop, landing or moving crouch")
    artifacts = summary["artifacts"]
    require(len(artifacts) == summary["artifactCount"] == len(required)
            and {a["phase"] for a in artifacts} == required, "Replay coverage")
    for a in artifacts:
        stem = a["artifactStem"]
        require(stem.startswith(run + "_") and Path(stem).name == stem, stem)
        require(a["requested"] and a["processed"] and a["screenshotFileExists"], stem)
        side = read(root / (stem + ".json"))
        idx = a["measurementSampleIndex"]
        require(0 <= idx < len(rows) and side["runId"] == run and side["artifactStem"] == stem
                and side["measurementSampleIndex"] == idx and side["measurementSample"] == rows[idx]
                and side["phase"] == a["phase"] == rows[idx]["phaseName"] == side["replaySample"]["phaseName"]
                and side["screenshotFileExists"]
                and side["replaySample"]["frame"] == a["requestedFrame"] == side["requestedFrame"]
                and side["processedFrame"] == a["processedFrame"] >= a["requestedFrame"], stem)
        require_image(root / (stem + ".png"))
        verify_pose(side["replaySample"], expected_mode)
        replay = side["replaySample"]
        if expected_mode == 2:
            require(owner_fit(replay), "Replay missed owner fit")
            if replay["reqPitch"] <= -60:
                require(replay["camPitch"] <= -60, "Missing replay downlook")
                verify_garment(replay)
    require(summary["failedPhaseCount"] == sum(p["failed"] for p in phases), "Failure count")
    for row in rows:
        require(row["copySource"] == roles["WorldBody"] and row["ownerMesh"] == roles["LocalBody"]
                and 0 <= row["phase"] < len(names) and names[row["phase"]] == row["phaseName"],
                f"Invalid identity at frame {row['frame']}")
        verify_pose(row, expected_mode)
    require(all(a["frame"] < b["frame"] for a, b in zip(rows, rows[1:])), "Unordered movement samples")
    verify_matrix_movement(rows, names, sprint)
    verify_driver(rows)
    misses = Counter(row["phaseName"] for row in rows if not owner_fit(row))
    for phase in phases:
        old = any(v >= 3 for k, v in phase.items() if k.startswith("maxConsecutive"))
        require(phase["reachedMotion"] is True, f"Unconfirmed motion for {phase['name']}")
        failed = (misses[phase["name"]] > 0 or (expected_mode != 2 and old))
        require(phase["proxyFailed"] is old and phase["fitFailures"] == misses[phase["name"]]
                and phase["failed"] is failed, f"Inconsistent phase verdict for {phase['name']}")


if __name__ == "__main__":
    try:
        verify(Path(sys.argv[1]), *sys.argv[2:])
    except (ValueError, KeyError, TypeError, IndexError, OSError) as exc:
        sys.exit(f"Invalid character artifacts: {exc}")
    print(f"Verified capture {sys.argv[2]} for {sys.argv[3]}")
