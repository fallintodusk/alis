"""Negative controls for the same evidence reader as standalone capture."""
import math
from contextlib import ExitStack
import json
from pathlib import Path
import unittest
from unittest.mock import patch

from validate_capture import verify_playback, verify_sprint, verify_framing_selection
from validate_capture import MATRIX, SPRINT_LOOP, owner_fit, verify, verify_garment, verify_matrix_movement, verify_driver


def playback(**changes):
    return dict(dict(playingLength=10, playingLoop=True, playingRate=1, motionContinuing=True, deltaSeconds=.03), **changes)


def sample(frame):
    row = dict(frame=frame, phase=frame - 1, validPose=True, targetValid=True, handsValid=True,
               evaluatedMode=2, initFrame=0, evalFrame=frame, copyFrame=frame, targetFrame=frame,
               sourceRevision=frame, finalRevision=frame)
    row.update(camPos="V(X=11.00, Z=161.00)", expectedEye="X=11.000 Y=0.000 Z=161.000",
               desiredNeckWorld="V(X=-13.19, Z=143.76)", consumedTargetWorld="X=-13.190 Y=0.000 Z=143.760")
    for name in ("head", "neck_01", "spine_05", "spine_03", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r"):
        row[name + "_dist"] = 20
    for side in "lr":
        for metric in ("PalmDeg", "FingerDeg", "WristDeg", "ReachCm", "WorldFlexDeg", "LocalFlexDeg"):
            row[side + metric] = 0
    return row


def movement(name, x=0, y=0, z=0, yaw=0):
    return dict(velocityX=x, velocityY=y, velocityZ=z, speed=math.hypot(x, y, z),
                grounded=not z, falling=bool(z), ctrlYaw=yaw, actorYaw=yaw, reqPitch=-79, camPitch=-79,
                crouched=name in ("Crouch", "CrouchRun"))


def motion_phase(name):
    if name in ("Sprint", "SprintForwardA", "SprintForwardB"):
        return movement(name, x=700)
    if name in ("Left", "Right", "StrafeL", "StrafeR"):
        return movement(name, y=-300 if name in ("Left", "StrafeL") else 300)
    if name == "Turn":
        return movement(name, x=-300, yaw=180)
    if name.endswith(("Jump", "Fall")):
        return movement(name, x=300 if name.startswith("Run") else 0, z=-300 if name.endswith("Fall") else 300)
    if name in ("Walk", "Run"):
        return movement(name, x=200 if name == "Walk" else 500)
    return movement(name, x=300 if name == "CrouchRun" else 0)


class ProbeControls(unittest.TestCase):
    def setUp(self):
        self.rows = []
        for i, phase in enumerate((0, 1, 2, 2, 2, 2, 2, 2, 3, 4, 5)):
            row = dict(sample(i + 1), phase=phase, crouched=i in (2, 3, 6, 7, 8),
                       underRoof=i in (7, 8), sweepHit=i == 7, fov=105 if i in (3, 4, 7, 8) else 90,
                       freeCeilingClearance=-12, ceilingClearance=6, nearClearance=5 if phase < 5 else -5,
                       openingBottomGapCm=9, sourceNeckChainDist=11.7, correctedNeckChainDist=11.7,
                       camPitch=0, head_camLocal="V(X=1)", neck_01_camLocal="V(X=1)",
                       correctedNeckChainErrorDist=0, upperAttachmentErrorCm=0,
                       sideClearance=8, frontBlocked=phase < 5, sideBlocked=phase >= 1)
            for role in ("world_", "local_"):
                row.update({role + "skinLOD": 0, role + "skinVertices": 80, role + "armVertices": 30})
                for prefix, active in (("", phase < 5), ("side_", phase >= 1)):
                    if active:
                        for key, value in dict(skinProjected=70, armProjected=28, skinClearance=1, armClearance=2,
                                               skinBone="hand_l", skinVertex=3).items():
                            row[prefix + role + key] = value
                for side in "lr":
                    for key, value in (("upperLength_", 25), ("lowerLength_", 24), ("radius_", 7)):
                        row[role + key + side] = value
                    for joint in ("hand_", "lowerarm_"):
                        if phase < 5:
                            row[role + joint + side] = 7
                        if phase >= 1:
                            row["side_" + role + joint + side] = 7
            self.rows.append(row)
        profile = dict(poses=5, freePoses=3, contactPoses=1, skippedPoses=1,
                       initialOverlaps=0, unresolved=0, missingArms=0, sweeps=18, maxSweeps=6, stanceSweeps=22, maxStanceSweeps=8,
                       stanceOverlaps=4, stancePenetrations=0, supportQueries=2, freeUs=8, contactUs=6, peakUs=6, visitedBones=20)
        self.report = dict(case="ViewContact", runId="fixture", samples=self.rows,
                           contactOwner=dict(profile, stanceSweeps=0, maxStanceSweeps=0, stanceOverlaps=0,
                                             supportQueries=0), contactWorld=profile.copy(),
                           images=[f"fixture_ViewContact_{i}.png" for i in range(6)])

    def check(self):
        with patch("validate_capture.read", return_value=self.report), patch("validate_capture.require_image"):
            verify(Path("."), "fixture", "ProjectIntegrationTests.Character.FirstPerson.ViewContact")

    def test_blocked_stand_hitch(self):
        blocked = next(r for r in self.rows if r["phase"] == 3)
        with patch("validate_capture.read", return_value=self.report), patch("validate_capture.require_image"):
            with self.assertRaisesRegex(ValueError, "Wrong capture"):
                verify(Path("."), "fixture", "BlockedStandHitch")
            self.report.update(case="BlockedStandHitch", images=[f"fixture_BlockedStandHitch_{i}.png" for i in range(6)])
            with patch.dict(blocked, dt=.34), self.assertRaisesRegex(ValueError, "blocked-stand hitch"):
                verify(Path("."), "fixture", "BlockedStandHitch")
            with patch.dict(blocked, dt=.016, blockedStandDelta=.328):
                verify(Path("."), "fixture", "BlockedStandHitch")
            for bad in (.016, .400, math.nan, None):
                with patch.dict(blocked, dt=.328, blockedStandDelta=bad), self.assertRaisesRegex(ValueError, "blocked-stand hitch"):
                    verify(Path("."), "fixture", "BlockedStandHitch")

    def test_crouch_garment(self):
        # Clean-map crouch run with the shirt out of frame, then floor and shadow only.
        row = dict(pixels=20736, lowerShirt=9, lowerPixels=16320, lowerGarment=2426)
        verify_garment(row)
        for key, bad in (("lowerGarment", 95), ("lowerGarment", 17000), ("lowerPixels", 0)):
            with patch.dict(row, {key: bad}), self.assertRaises(ValueError):
                verify_garment(row)

    def test_owner_fit(self):
        row = dict(sample(1), openingBottomGapCm=9, sourceNeckChainDist=11.7, correctedNeckChainDist=11.7,
                   correctedNeckChainErrorDist=0, upperAttachmentErrorCm=0, neckGapExceeded=True, rayHit=True)
        self.assertTrue(owner_fit(row))
        for key, bad in (("upperAttachmentErrorCm", 1), ("openingBottomGapCm", -4.03),
                         ("upperarm_l_dist", 11.34), ("spine_05_dist", 9)):
            with self.subTest(key=key), patch.dict(row, {key: bad}):
                self.assertFalse(owner_fit(row))
        with patch.dict(row, correctedNeckChainDist=17, correctedNeckChainErrorDist=0), self.assertRaises(ValueError):
            owner_fit(row)

    def test_opening_controls(self):
        trials = [dict(sample(i + 10), trial=i, targetValid=i not in (3, 7),
                       openingBottomGapCm=-3 if i in (3, 7) else 9) for i in range(8)]
        report = dict(case="BodyPresentation", runId="fixture", samples=self.rows + trials,
                      images=[f"fixture_BodyPresentation_{i}.png" for i in range(16)])
        with patch("validate_capture.read", return_value=report), patch("validate_capture.require_image"):
            verify(Path("."), "fixture", "BodyPresentation")
            for index, value in ((3, 9), (7, 0), (6, -3), (2, 5)):
                with patch.dict(trials[index], openingBottomGapCm=value), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "BodyPresentation")

    def test_matrix_controls(self):
        names = [name + "_MaxDown" for name in MATRIX] + ["Settle"]
        rows = [dict(motion_phase(name), phaseName=phase, frame=i + 1)
                for i, (name, phase) in enumerate(zip(MATRIX + ["Settle"], names))]
        verify_matrix_movement(rows, names, False)
        for i, changes in ((6, movement("RunJump", z=300)), (7, movement("RunJumpFall", z=-300)),
                           (12, movement("StrafeL", y=-300, yaw=180)), (13, movement("StrafeR", y=-300)),
                           (1, movement("Sprint", z=700)), (1, movement("Sprint", x=700, z=1)),
                           (4, movement("JumpFall", z=300)), (6, movement("RunJump", x=300, z=-300)),
                           (8, dict(grounded=False)), (12, dict(ctrlYaw=math.nan)),
                           (9, dict(crouched=False)), (11, dict(camPitch=0)), (14, dict(speed=50))):
            with self.subTest(phase=i, changes=changes), patch.dict(rows[i], changes), self.assertRaises(ValueError):
                verify_matrix_movement(rows, names, False)
        # Touchdown can be recorded before the nominal Land phase.
        touchdown = dict(rows[8], phaseName=names[7])
        verify_matrix_movement(rows[:8] + [touchdown] + rows[8:], names, False)
        with self.assertRaises(ValueError):
            verify_matrix_movement(rows[:7] + [touchdown] + rows[7:], names, False)
        with self.assertRaises(ValueError):
            verify_matrix_movement(rows[:8] + [touchdown, rows[7]] + rows[8:], names, False)

    def test_transition_only(self):
        for gait, name in enumerate(("Walk", "Run", "Sprint")):
            incoming = "Run" if name == "Walk" else "Walk"
            clip = f"M_Neutral_Transition_{incoming}_to_{name}_Lfoot"
            samples = [playback(frame=i, gait=gait, speed=700, playingTime=i / 60, motionWeight=1,
                            motionDatabase=f"PSD_Dense_Stand_{name}_Loops", playingSequence=clip, motionAsset=clip)
                       for i in range(1, 121)]
            shot = dict(phaseName=name, gait=gait, views=len(samples), frame=120, speedCap=700, selection=samples)
            with self.subTest(gait=name), self.assertRaises(ValueError):
                verify_framing_selection(shot)
            if name == "Sprint":
                with self.assertRaises(ValueError):
                    verify_sprint(samples)

            loop = f"M_Neutral_{name}_Loop_F"
            for row in samples:
                row.update(playingSequence=loop, motionAsset=loop, playingLoop=False)
            with self.subTest(non_looping=name), self.assertRaises(ValueError):
                verify_framing_selection(shot)
            for row in samples:
                row["playingLoop"] = True
            verify_framing_selection(shot)
            for row in samples[::2]:
                row["speed"] = 0
            with self.subTest(interrupted=name), self.assertRaises(ValueError):
                verify_framing_selection(shot)

    def test_playback_progress(self):
        def samples(times):
            return [dict(frame=i, playingSequence="loop", playingTime=t, playingLength=1, playingLoop=True,
                         playingRate=1, motionContinuing=True, deltaSeconds=.1) for i, t in enumerate(times)]
        verify_playback(samples([.8, .9, 0, .1]))
        seek = samples([.4, .5, .2, .3])
        seek[2]["motionContinuing"] = False
        verify_playback(seek)
        for times in ([.1, .2] * 60, [.4, .5, .2, .3], [0, .1, 1.2], [.1, .9]):
            with self.subTest(times=times[:4]), self.assertRaises(ValueError):
                verify_playback(samples(times))

    def test_driver_controls(self):
        phases = ("Sprint", "Jump", "JumpFall", "JumpLand", "Settle")
        rows = [dict(playback(), **motion_phase(name), phaseName=name + "_MaxDown", frame=i+1, evalFrame=i+1, gait=2 if i == 0 else 1,
                     justLanded=i == 3, landVelocityZ=-300 if i == 3 else 0,
                     driver_root_z=-90, driver_pelvis_z=-3, driver_head_z=50, world_root_z=-90,
                     world_pelvis_z=-4, world_head_z=54, sourceHeadActorZ=54, motionWeight=1,
                     motionAsset="M_Neutral_Sprint_Loop_F", motionDatabase="PSD_Dense_Stand_Sprint_Loops",
                     playingSequence="M_Neutral_Sprint_Loop_F", playingTime=i / 10, deltaSeconds=.1, sequence_head_z=140)
                for i, name in enumerate(phases)]
        for r in rows[1:3]:
            r.update(motionDatabase="PSD_Dense_Jumps", motionAsset="M_Neutral_Jump_F_Start_Stand_Rfoot",
                     playingSequence="M_Neutral_Jump_F_Start_Stand_Rfoot")
        for r in rows[3:]:
            r.update(motionDatabase="PSD_Dense_Stand_Idle_Lands_Light", motionAsset="M_Neutral_Jump_F_Land_Stand_Light_Lfoot",
                     playingSequence="M_Neutral_Jump_F_Land_Stand_Light_Lfoot")
        # A single matching frame cannot demonstrate sustained selection.
        with self.assertRaises(ValueError):
            verify_driver(rows)
        steady = dict(rows[0], frame=0, evalFrame=0, playingTime=0)
        rows[0]["playingTime"] = .1
        verify_driver([steady, *rows])
        for jump in ("M_Neutral_Jump_F_Off_Walk_Lfoot", "M_Neutral_Jump_B_Start_Lfoot"):
            with patch.dict(rows[2], motionAsset=jump, playingSequence=jump):
                verify_driver([steady, *rows])
        with patch.dict(rows[2], playingSequence=rows[3]["playingSequence"]), self.assertRaises(ValueError):
            verify_driver([steady, *rows])
        wrong = dict(motionAsset="M_Neutral_Run_Loop_F", motionDatabase="PSD_Dense_Stand_Run_Loops",
                     playingSequence="M_Neutral_Run_Loop_F")
        with patch.dict(rows[0], wrong), self.assertRaises(ValueError):
            verify_driver(rows)
        start = dict(rows[0], **wrong)
        transition = dict(rows[0], motionAsset="M_Neutral_Transition_Run_to_Sprint_Rfoot",
                          playingSequence="M_Neutral_Transition_Run_to_Sprint_Lfoot")
        first = dict(rows[0], motionDatabase="PSD_Dense_Stand_Sprint_Starts",
                     motionAsset="M_Neutral_Sprint_Start_F_Rfoot", playingSequence="M_Neutral_Sprint_Start_F_Rfoot")
        verify_driver([dict(first, frame=0), transition, dict(rows[0], frame=2), dict(rows[0], frame=3, playingTime=.2),
                       dict(rows[0], frame=4, playingTime=.3)])
        for invalid in ([start, transition, start], [first, first, transition],
                        [transition, rows[0], start], [first, transition, dict(rows[0], **wrong), rows[0]]):
            with self.assertRaises(ValueError):
                verify_driver(invalid)
        for key in ("motionAsset", "motionDatabase", "playingSequence"):
            with self.subTest(key=key), patch.dict(start, {key: "None"}), self.assertRaises(ValueError):
                verify_driver([start, transition, rows[0]])
        for i, key, value in ((0, "gait", 2.5), (0, "playingTime", 0), (2, "motionDatabase", "PSD_Dense_Stand_Idles"),
                              (4, "playingSequence", "M_Neutral_Stand_Idle_Loop"),
                              (0, "gait", 1), (0, "motionDatabase", ""), (0, "sequence_head_z", math.nan),
                              (0, "motionDatabase", "PSD_Dense_Stand_Run_Loops"), (3, "landVelocityZ", -.01),
                              (0, "motionAsset", "M_Neutral_Run_Loop_F"), (1, "motionAsset", "None"),
                              (1, "world_head_z", 0), (3, "justLanded", False), (3, "landVelocityZ", 0),
                              (4, "justLanded", True), (2, "landVelocityZ", -99)):
            with self.subTest(field=key), patch.dict(rows[i], {key: value}), self.assertRaises(ValueError):
                verify_driver([steady, *rows])

    def test_action_selection(self):
        for name, bank, clip in (("SprintStopA", "Stand_Run_Stops", "Run_Stop_F_Lfoot"),
                                 ("Crouch", "Crouch_Idles", "Transition_Stand_to_Crouch"),
                                 ("CrouchRun", "Crouch_Walk_Loops", "Crouch_Loop_F")):
            rows = [dict(playback(), **motion_phase(name), phaseName=name + "_MaxDown", frame=i, evalFrame=i,
                         justLanded=False, landVelocityZ=0, driver_root_z=-90, driver_pelvis_z=-3, driver_head_z=50,
                         world_root_z=-90, world_pelvis_z=-4, world_head_z=54, sourceHeadActorZ=54,
                         motionWeight=1, motionDatabase="PSD_Dense_" + bank, playingTime=i / 60,
                         motionAsset="M_Neutral_" + clip, playingSequence="M_Neutral_" + clip, sequence_head_z=140)
                    for i in range(1, 5)]
            verify_driver(rows)
            if name == "SprintStopA":
                idle = dict(rows[2], motionDatabase="PSD_Dense_Stand_Idles", motionAsset="M_Neutral_Stand_Idle_Loop",
                            playingSequence="M_Neutral_Stand_Idle_Loop")
                verify_driver([*rows[:2], idle])
                for bad in ([idle, dict(idle, frame=4, playingTime=.08)], [*rows[:2], dict(idle, speed=4)],
                            [*rows[:2], idle, rows[-1]]):
                    with self.assertRaises(ValueError):
                        verify_driver(bad)
            for key, value in (("motionAsset", "M_Neutral_Run_Loop_F"), ("motionDatabase", "PSD_Dense_Stand_Run_Loops"),
                               ("playingSequence", "M_Neutral_Run_Loop_F")):
                with patch.dict(rows[2], {key: value}), self.subTest(name=name, key=key), self.assertRaises(ValueError):
                    verify_driver(rows)

    def test_sprint_loop(self):
        names = [name + "_MaxDown" for name in SPRINT_LOOP] + ["SprintStopFinalSettle"]
        rows = [dict(motion_phase(name), phaseName=phase, frame=i + 1)
                for i, (name, phase) in enumerate(zip(SPRINT_LOOP + ["Settle"], names))]
        verify_matrix_movement(rows, names, True)
        with patch.dict(rows[2], velocityX=-700), self.assertRaises(ValueError):
            verify_matrix_movement(rows, names, True)

    def test_motion_controls(self):
        rows = []
        for phase in ("level", "jump", "runJump", "sprint", "flat", "stairs"):
            for i in range(6):
                frame = len(rows) + 1
                jump = phase in ("level", "jump", "runJump")
                air = jump and i in (2, 3)
                rows.append(dict(frame=frame, eval=frame, dt=.03, phase=phase, falling=str(int(air)), vz=5-i*2,
                                 justLanded=str(int(jump and i == 4)), landVelocityZ=-1 if jump and i == 4 else 0,
                                 sequence="M_Neutral_Sprint_Loop_F" if phase == "sprint" else "clip",
                                 sequenceHeadZ=120, sequencePelvisZ=80, gait="2" if phase == "sprint" else "1",
                                 speed=(650 if phase == 'sprint' else 500) if i < 5 else 0, pitch=0 if phase == "level" else -79, gap=9,
                                 eye_x=0, eye_y=0, eye_z=73, world_head_x=0, world_head_y=0, world_head_z=6,
                                 eyeToWorld=67, step=i if phase == "stairs" else -1))
        selection = [playback(frame=row["frame"], playingSequence=row["sequence"], playingTime=row["frame"] / 60,
                          motionDatabase="PSD_Dense_Stand_Sprint_Loops" if row["phase"] == "sprint" else "fixture",
                          motionAsset=row["sequence"], motionWeight=1, gait=int(row["gait"]),
                          blendStack=[dict(asset=row["sequence"], blendIn=1, time=row["frame"] / 60, profileBones=0, storedPose=False)])
                     for row in rows]
        for row, trace in zip(rows, selection):
            row.update(driver_root_z=-90, driver_pelvis_z=-3, driver_head_z=4, world_root_z=-90, world_pelvis_z=-2)
            trace.update({key: row[key] for key in ("driver_root_z", "driver_pelvis_z", "driver_head_z",
                                                    "world_root_z", "world_pelvis_z", "world_head_z")})
            trace["driverControls"] = [dict(type="AnimNode_" + node, alpha=1, branchWeight=1)
                                       for node in ("FootPlacement", "LegIK")]
            trace.update(sequence_head_z=120, sequence_pelvis_z=80, justLanded=row["justLanded"] == "1",
                         landVelocityZ=row["landVelocityZ"], deltaSeconds=row["dt"], openingBottomGapCm=row["gap"])
            if row["phase"] in ("flat", "stairs"):
                clip = "M_Neutral_Run_Loop_F"
                trace["motionDatabase"] = "PSD_Dense_Stand_Run_Loops"
                row["sequence"] = trace["playingSequence"] = trace["motionAsset"] = trace["blendStack"][0]["asset"] = clip
            if row["falling"] == "1" or trace["justLanded"]:
                clip = "M_Neutral_Jump_F_Land_Run_Light_Rfoot" if trace["justLanded"] else "M_Neutral_Jump_F_Start_Run_Lfoot"
                trace["motionDatabase"] = "PSD_Dense_Stand_Run_Lands_Light" if trace["justLanded"] else "PSD_Dense_Jumps"
                row["sequence"] = trace["playingSequence"] = trace["motionAsset"] = trace["blendStack"][0]["asset"] = clip
        with patch("pathlib.Path.read_text", side_effect=lambda **_: "\n".join(map(json.dumps, selection))), \
                patch("pathlib.Path.open"), patch("validate_capture.csv.DictReader", side_effect=lambda _: rows), \
                patch("validate_capture.require_image"):
            verify(Path("."), "fixture", "JumpAndStairs")
            for node in selection[-3]["driverControls"]:
                for key in ("alpha", "branchWeight"):
                    for value in (0, True, float("nan"), 2):
                        with self.subTest(key=key, value=value), patch.dict(node, {key: value}), \
                                self.assertRaisesRegex(ValueError, "grounding"):
                            verify(Path("."), "fixture", "JumpAndStairs")
            controls = selection[-3]["driverControls"]
            for broken in (None, controls[:1], controls + controls[:1]):
                with patch.dict(selection[-3], driverControls=broken), self.assertRaisesRegex(ValueError, "grounding"):
                    verify(Path("."), "fixture", "JumpAndStairs")
            start = "M_Neutral_Run_Start_F_Rfoot"
            for first in (-12, -6):
                with ExitStack() as edits:
                    for offset in range(5):
                        i = first + offset
                        edits.enter_context(patch.dict(rows[i], sequence=start))
                        edits.enter_context(patch.dict(selection[i], motionDatabase="PSD_Dense_Stand_Run_Starts",
                                                      playingSequence=start, motionAsset=start, playingLoop=False))
                        edits.enter_context(patch.dict(selection[i]["blendStack"][0], asset=start))
                        if offset == 1:
                            verify(Path("."), "fixture", "JumpAndStairs")
                        if offset >= 3:
                            with self.assertRaisesRegex(ValueError, "Run loop"):
                                verify(Path("."), "fixture", "JumpAndStairs")
                    # An acceleration that only reaches speed for two frames is still a start.
                    for offset, speed in enumerate((80, 200, 400)):
                        edits.enter_context(patch.dict(rows[first + offset], speed=speed))
                    verify(Path("."), "fixture", "JumpAndStairs")
            # One running tread must not validate the rest of the descent.
            with ExitStack() as edits:
                for i in range(-5, -1):
                    edits.enter_context(patch.dict(rows[i], speed=400))
                verify(Path("."), "fixture", "JumpAndStairs")
                idle = "M_Neutral_Stand_Idle_Loop"
                for i in range(-5, -1):
                    edits.enter_context(patch.dict(rows[i], sequence=idle))
                    edits.enter_context(patch.dict(selection[i], motionDatabase="PSD_Dense_Stand_Idles",
                                                  motionAsset=idle, playingSequence=idle))
                    edits.enter_context(patch.dict(selection[i]["blendStack"][0], asset=idle))
                with self.assertRaisesRegex(ValueError, "Wrong selection"):
                    verify(Path("."), "fixture", "JumpAndStairs")
            stop = "M_Neutral_Walk_Stop_F_Rfoot"
            with patch.dict(rows[-2], speed=80, sequence=stop), patch.dict(selection[-2], motionAsset=stop,
                    playingSequence=stop, motionDatabase="PSD_Dense_Stand_Walk_Stops"), \
                    patch.dict(selection[-2]["blendStack"][0], asset=stop):
                verify(Path("."), "fixture", "JumpAndStairs")
                with patch.dict(rows[-3], speed=70), self.assertRaisesRegex(ValueError, "Wrong selection"):
                    verify(Path("."), "fixture", "JumpAndStairs")
            for bad in (1001, 8, -2):
                with self.subTest(step=bad), patch.dict(rows[-2], step=bad), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "JumpAndStairs")
            with patch.dict(rows[-4], step=6), self.assertRaisesRegex(ValueError, "Reversed descent"):
                verify(Path("."), "fixture", "JumpAndStairs")
            idle = "M_Neutral_Stand_Idle_Loop"
            with patch.dict(rows[-2], sequence=idle), patch.dict(selection[-2], playingSequence=idle,
                    motionAsset=idle, motionDatabase="PSD_Dense_Stand_Idles"), \
                    patch.dict(selection[-2]["blendStack"][0], asset=idle), self.assertRaises(ValueError):
                verify(Path("."), "fixture", "JumpAndStairs")
            for key, value in (("justLanded", False), ("landVelocityZ", 0), ("world_head_z", 9999),
                               ("openingBottomGapCm", -1), ("driver_root_z", -12), ("sequence_head_z", 5), ("deltaSeconds", .3)):
                with self.subTest(key=key), patch.dict(selection[16], {key: value}), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "JumpAndStairs")
            for index in (14, 16):
                clip = "M_Neutral_Run_Loop_F"
                with patch.dict(rows[index], sequence=clip), patch.dict(selection[index], motionAsset=clip,
                        playingSequence=clip, motionDatabase="PSD_Dense_Stand_Run_Loops"), \
                        patch.dict(selection[index]["blendStack"][0], asset=clip), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "JumpAndStairs")
            for key, value in (("frame", 1), ("blendStack", []), ("motionAsset", "None"), ("playingSequence", "wrong")):
                with patch.dict(selection[1], {key: value}), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "JumpAndStairs")
            with patch.dict(selection[1]["blendStack"][0], blendIn=math.nan), self.assertRaises(ValueError):
                verify(Path("."), "fixture", "JumpAndStairs")
            for key, value in (("motionAsset", "M_Neutral_Run_Loop_F"), ("motionDatabase", "PSD_Dense_Stand_Run_Loops"),
                               ("gait", 1), ("playingTime", 99)):
                with patch.dict(selection[20], {key: value}), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "JumpAndStairs")
            with patch.dict(rows[19], sequence="M_Neutral_Run_Loop_F"), self.assertRaises(ValueError):
                verify(Path("."), "fixture", "JumpAndStairs")
            for index, key, value in ((1, "eval", 1), (6, "eyeToWorld", 12), (16, "justLanded", "0"),
                                      (16, "landVelocityZ", -.01), (18, "gait", 1), (12, "sequence", ""), (17, "speed", 100),
                                      (23, "speed", 100), (35, "speed", 100), (25, "gap", -1)):
                with patch.dict(rows[index], {key: value}), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "JumpAndStairs")
            rows.pop(9)
            with self.assertRaises(ValueError):
                verify(Path("."), "fixture", "JumpAndStairs")

    def test_complete(self):
        self.check()

    def test_contact_controls(self):
        for role in ("contactWorld", "contactOwner"):
            for key, value in (("poses", 4), ("contactPoses", 0), ("initialOverlaps", 1),
                               ("missingArms", 1), ("unresolved", 1), ("peakUs", float("nan")),
                               ("stanceOverlaps", 0 if role == "contactWorld" else 1), ("stanceOverlaps", 6), ("stancePenetrations", -1),
                               ("supportQueries", -1), ("supportQueries", 145),
                               ("sweeps", 0), ("maxSweeps", 17), ("maxStanceSweeps", 34), ("stanceSweeps", 500), ("visitedBones", 0 if role == "contactWorld" else -1)):
                with self.subTest(role=role, key=key), patch.dict(self.report[role], {key: value}), self.assertRaises(ValueError):
                    self.check()

    def test_joint_envelope(self):
        for plane in ("", "side_"):
            for role in ("world_", "local_"):
                for joint in ("hand_", "lowerarm_"):
                    key = plane + role + joint + "r"
                    with self.subTest(key=key), patch.dict(self.rows[1], {key: 1}), self.assertRaisesRegex(ValueError, "sphere"):
                        self.check()
        for i, key, bad in ((0, "nearClearance", -1), (10, "sideClearance", 0), (3, "sideClearance", math.nan),
                            (2, "frontBlocked", False), (10, "sideBlocked", False), (8, "local_radius_r", 1),
                            (6, "world_lowerLength_l", math.inf), (6, "world_upperLength_r", 0),
                            (10, "side_world_hand_l", 6.98)):
            with self.subTest(key=key), patch.dict(self.rows[i], {key: bad}), self.assertRaises(ValueError):
                self.check()
        scaled = dict(world_upperLength_r=31.25, world_lowerLength_r=30, world_radius_r=8.75,
                      world_lowerarm_r=8.75, world_hand_r=8.75)
        with patch.dict(self.rows[0], scaled):
            self.check()
            with patch.dict(self.rows[0], world_hand_r=7.1), self.assertRaisesRegex(ValueError, "sphere"):
                self.check()

    def test_wall_recovery_behind_eye(self):
        row = self.rows[9]
        row.update(openingBottomGapCm=5.9086, head_camLocal="V(X=-19.82, Z=4.37)",
                   neck_01_camLocal="V(X=-19.82, Z=-5.85)")
        self.check()
        for key, value in (("head_camLocal", "V(X=1)"), ("neck_01_camLocal", "V(X=-4)"),
                           ("camPitch", -79), ("openingBottomGapCm", math.nan)):
            with patch.dict(row, {key: value}), self.assertRaises(ValueError):
                self.check()

    def test_wall_pose_controls(self):
        for key, value in (("openingBottomGapCm", -1), ("upperarm_l_dist", 10), ("upperAttachmentErrorCm", 1)):
            with patch.dict(self.rows[3], {key: value}), self.assertRaises(ValueError):
                self.check()

    def test_skin_controls(self):
        self.check()
        for i, key, value in ((0, "world_skinClearance", -.02), (1, "side_local_armClearance", -.02),
                              (10, "side_world_skinClearance", math.nan), (0, "local_skinProjected", 0),
                              (1, "world_armProjected", 31), (1, "side_local_skinBone", ""),
                              (1, "world_skinLOD", -1), (2, "world_skinVertex", -1)):
            with self.subTest(field=key), patch.dict(self.rows[i], {key: value}), self.assertRaises(ValueError):
                self.check()

    def test_descent_controls(self):
        for index, key, value in ((4, "crouched", True), (7, "sweepHit", False), (3, "fov", 90),
                                  (7, "freeCeilingClearance", 1), (8, "ceilingClearance", -1),
                                  (8, "underRoof", False), (9, "crouched", True)):
            with self.subTest(field=key), patch.dict(self.rows[index], {key: value}), self.assertRaises(ValueError):
                self.check()

    def test_frozen_or_future_evaluation(self):
        self.rows = [sample(i + 1) for i in range(6)]
        self.report["samples"] = self.rows
        for i, row in enumerate(self.rows):
            row.update(frame=120 + i, copyFrame=10, targetFrame=10, evalFrame=10,
                       sourceRevision=3, finalRevision=3)
        with self.assertRaisesRegex(ValueError, "evaluation"):
            self.check()
        for delta in (-1, 1):
            for row in self.rows:
                stamp = row["frame"] + delta
                row.update(copyFrame=stamp, targetFrame=stamp, evalFrame=stamp)
            with self.subTest(delta=delta), self.assertRaisesRegex(ValueError, "evaluation"):
                self.check()

    def test_invalid_pose(self):
        for key, value in (("lWristDeg", float("nan")), ("targetValid", False), ("evaluatedMode", 3),
                           ("camPos", "V(X=23.00, Z=161.00)"), ("consumedTargetWorld", "X=0 Y=0 Z=143.76"),
                           ("copyFrame", 8), ("targetFrame", 0), ("sourceRevision", 99), ("frame", 2)):
            with self.subTest(field=key), patch.dict(self.rows[0], {key: value}), self.assertRaises(ValueError):
                self.check()
        del self.rows[0]["neck_01_dist"]
        with self.assertRaises(KeyError):
            self.check()

    def test_framing_coverage(self):
        names = "Idle Walk Run Sprint Brake Jump Land Left Right Crouch CrouchRun Recover Turn".split()
        rows = [dict(sample(2*i), **motion_phase(name), phase=i-1, phaseName=name, views=1, worstFrame=2*i, neckClearance=8,
                     cutClearance=8, pixels=100, lowerShirt=25, lowerPixels=50, lowerGarment=12) for i, name in enumerate(names, 1)]
        for row in rows:
            row.update(views=2, selection=[playback(frame=f, gait=1, motionWeight=1, motionDatabase="PSD_Dense_Stand_Idles",
                                                motionAsset="idle", playingSequence="idle", playingTime=f / 60, speed=row["speed"])
                                           for f in (row["frame"]-1, row["frame"])])
        for gait, row in enumerate(rows[1:4]):
            row.update(gait=gait, speedCap=row["speed"])
            name = names[gait+1]
            clip = f"M_Neutral_{name}_Loop_F"
            for entry in row["selection"]:
                entry.update(gait=gait, motionDatabase=f"PSD_Dense_Stand_{name}_Loops", motionAsset=clip, playingSequence=clip)
        rows[6]["descent"] = dict(movement("Fall", z=-100), frame=13)
        report = dict(case="OwnerFraming", runId="fixture", samples=rows,
                      images=[f"fixture_OwnerFraming_{i}.png" for i in range(len(rows))])
        with patch("validate_capture.read", return_value=report), patch("validate_capture.require_image"):
            verify(Path("."), "fixture", "OwnerFraming")
            for key, value in (("playingSequence", "M_Neutral_Run_Loop_F"), ("motionAsset", "M_Neutral_Run_Loop_F"),
                               ("motionDatabase", "PSD_Dense_Stand_Run_Loops"), ("gait", 1), ("frame", 4)):
                with patch.dict(rows[1]["selection"][0], {key: value}), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "OwnerFraming")
            for i, changes in ((1, dict(movement("Run", x=500), gait=1, speedCap=500)), (1, dict(gait=1)),
                               (1, dict(speedCap=500)), (2, dict(gait=0)), (3, dict(gait=1)),
                               (1, dict(velocityX=-200)), (5, dict(velocityZ=-300)), (7, dict(velocityY=300)),
                               (8, dict(velocityY=-300)), (10, dict(crouched=False)), (12, dict(actorYaw=0)),
                               (12, dict(velocityX=300)), (3, dict(grounded=False)), (4, movement("Brake", y=50))):
                with self.subTest(i=i), patch.dict(rows[i], changes), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "OwnerFraming")
            for key, value in (("frame", 9), ("velocityZ", 50), ("grounded", True)):
                with patch.dict(rows[6]["descent"], {key: value}), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "OwnerFraming")
            for field, value in (("views", 0), ("phaseName", "Idle"), ("cutClearance", float("nan")),
                                 ("lowerShirt", -1), ("worstFrame", 999)):
                with patch.dict(rows[9], {field: value}), self.assertRaises(ValueError):
                    verify(Path("."), "fixture", "OwnerFraming")

    def test_missing_phase_or_stale_image(self):
        with patch.dict(self.report, samples=self.rows[1:]), self.assertRaises(ValueError):
            self.check()
        self.report["images"][0] = "stale_ViewContact_0.png"
        with self.assertRaises(ValueError):
            self.check()


if __name__ == "__main__":
    unittest.main()
