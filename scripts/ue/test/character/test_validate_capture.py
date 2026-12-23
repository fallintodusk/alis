"""Negative controls for the same evidence reader as standalone capture."""
import math
from pathlib import Path
import unittest
from unittest.mock import patch

from validate_capture import MATRIX, SPRINT_LOOP, owner_fit, verify, verify_garment, verify_matrix_movement, verify_driver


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
                       freeUs=8, contactUs=6, peakUs=6, visitedBones=20)
        self.report = dict(case="ViewContact", runId="fixture", samples=self.rows,
                           contactOwner=profile.copy(), contactWorld=profile.copy(),
                           images=[f"fixture_ViewContact_{i}.png" for i in range(6)])

    def check(self):
        with patch("validate_capture.read", return_value=self.report), patch("validate_capture.require_image"):
            verify(Path("."), "fixture", "ProjectIntegrationTests.Character.FirstPerson.ViewContact")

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

    def test_driver_controls(self):
        phases = ("Sprint", "Jump", "JumpFall", "JumpLand", "Settle")
        rows = [dict(motion_phase(name), phaseName=name + "_MaxDown", frame=i+1, evalFrame=i+1, gait=2 if i == 0 else 1,
                     justLanded=i == 3, landVelocityZ=-300 if i == 3 else 0,
                     driver_root_z=-90, driver_pelvis_z=-3, driver_head_z=50, world_root_z=-90,
                     world_pelvis_z=-4, world_head_z=54, sourceHeadActorZ=54, motionWeight=1,
                     motionAsset="M_Neutral_Sprint_Loop_F", motionDatabase="PSD_Dense_Stand_Sprint_Loops",
                     playingSequence="M_Neutral_Sprint_Loop_F", sequence_head_z=140)
                for i, name in enumerate(phases)]
        verify_driver(rows)
        wrong = dict(motionAsset="M_Neutral_Run_Loop_F", motionDatabase="PSD_Dense_Stand_Run_Loops",
                     playingSequence="M_Neutral_Run_Loop_F")
        with patch.dict(rows[0], wrong), self.assertRaises(ValueError):
            verify_driver(rows)
        start = dict(rows[0], **wrong)
        transition = dict(rows[0], motionAsset="M_Neutral_Transition_Run_to_Sprint_Rfoot",
                          playingSequence="M_Neutral_Transition_Run_to_Sprint_Lfoot")
        verify_driver([start, transition])
        for key in ("motionAsset", "motionDatabase", "playingSequence"):
            with self.subTest(key=key), patch.dict(start, {key: "None"}), self.assertRaises(ValueError):
                verify_driver([start, transition])
        for i, key, value in ((0, "gait", 1), (0, "motionDatabase", ""), (0, "sequence_head_z", math.nan),
                              (0, "motionDatabase", "PSD_Dense_Stand_Run_Loops"), (3, "landVelocityZ", -.01),
                              (0, "motionAsset", "M_Neutral_Run_Loop_F"), (1, "motionAsset", "None"),
                              (1, "world_head_z", 0), (3, "justLanded", False), (3, "landVelocityZ", 0),
                              (4, "justLanded", True), (2, "landVelocityZ", -99)):
            with self.subTest(field=key), patch.dict(rows[i], {key: value}), self.assertRaises(ValueError):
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
                                 sequenceHeadZ=120, sequencePelvisZ=80, gait=2 if phase == "sprint" else 1,
                                 speed=(650 if phase == 'sprint' else 500) if i < 5 else 0, pitch=0 if phase == "level" else -79, gap=9,
                                 eye_x=0, eye_y=0, eye_z=73, world_head_x=0, world_head_y=0, world_head_z=6,
                                 eyeToWorld=67, step=i if phase == "stairs" else -1))
        with patch("pathlib.Path.open"), patch("validate_capture.csv.DictReader", side_effect=lambda _: rows), \
                patch("validate_capture.require_image"):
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
        for gait, row in enumerate(rows[1:4]):
            row.update(gait=gait, speedCap=row["speed"])
        rows[6]["descent"] = dict(movement("Fall", z=-100), frame=13)
        report = dict(case="OwnerFraming", runId="fixture", samples=rows,
                      images=[f"fixture_OwnerFraming_{i}.png" for i in range(len(rows))])
        with patch("validate_capture.read", return_value=report), patch("validate_capture.require_image"):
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
