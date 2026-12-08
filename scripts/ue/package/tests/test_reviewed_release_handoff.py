import json
import os
import shutil
import subprocess
import unittest
from pathlib import Path
from unittest import mock

if __package__:
    from . import test_prepare_release as v1
    from . import test_prepare_release_v4 as v4
else:
    import test_prepare_release as v1
    import test_prepare_release_v4 as v4


PROJECT = Path(__file__).resolve().parents[4]
PACKAGE = PROJECT / "scripts/ue/package"
PUBLISHER = PROJECT / "scripts/git/mirror/publish_reviewed_release_source.ps1"


@unittest.skipUnless(os.name == "nt", "Native Windows release entry points")
class ReviewedReleaseHandoffTests(unittest.TestCase):
    def setUp(self) -> None:
        self.fixture = v1.PrepareReleaseTests("test_prepare_and_approve_bind_exact_release")
        self.fixture.setUp()
        self.addCleanup(self.fixture.tearDown)
        self.addCleanup(self.fixture.doCleanups)
        self.releases = self.fixture.root / "release"
        self.remote = self.fixture.root / "remote.git"
        self.git("init", "--bare", "-q", str(self.remote))

    def git(self, *args: str, repo: Path = PROJECT) -> str:
        result = subprocess.run(
            ["git", "-C", str(repo), *args], check=True, capture_output=True, text=True
        )
        return result.stdout.strip()

    def make_workspace_v1(self) -> tuple[str, Path]:
        tag = "v2.0.0"
        candidate = self.releases / "inputs" / tag / "public-source"
        candidate.parent.mkdir(parents=True)
        output = self.releases / tag
        fixture = self.fixture
        v1.MODULE.prepare_release(
            fixture.inputs(), output / "github", [fixture.player_archive], fixture.archive_report
        )
        v4.workspace.initialize_workspace(output, fixture.candidate, tag[1:])
        v4.workspace.adopt_game(output, fixture.candidate)
        fixture.public.rename(candidate)
        return tag, candidate

    def make_workspace_v2(self, base: Path) -> tuple[str, Path]:
        tag = "v2.1.0"
        candidate = self.releases / "inputs" / tag / "public-source"
        candidate.parent.mkdir(parents=True)
        self.git("clone", "--no-tags", "--no-hardlinks", "-q", str(base), str(candidate))
        self.git("config", "user.name", "test", repo=candidate)
        self.git("config", "user.email", "test@localhost", repo=candidate)
        self.git("commit", "--allow-empty", "-q", "-m", "next reviewed candidate", repo=candidate)
        self.git("tag", "-a", tag, "-m", "reviewed", repo=candidate)
        fixture = v4.PrepareReleaseV4Tests()
        fixture.root = self.fixture.root / "v4"
        inputs, validated, windows_report, linux_game, linux_report, acceptance = fixture.make_fixture()
        validated["public_revision"] = self.git("rev-parse", "HEAD", repo=candidate)
        validated["public_tree"] = self.git("rev-parse", "HEAD^{tree}", repo=candidate)
        output = self.releases / tag
        github = output / "github"
        github.mkdir(parents=True)
        for part in validated["archive_report"]["parts"]:
            shutil.copy2(windows_report.parent / part["name"], github)
        windows_report = Path(shutil.copy2(windows_report, github))
        with mock.patch.object(v4.legacy, "validate_inputs", return_value=validated):
            v4.release_v4.prepare(inputs, github, windows_report, linux_game, linux_report, acceptance)
        candidates = {"windows-x86_64": inputs.player_package_root / "Windows", "linux-x86_64": linux_game}
        v4.workspace.initialize_workspace_v2(output, candidates, tag[1:])
        v4.workspace.adopt_platforms(output, candidates)
        return tag, candidate

    def run_script(self, script: Path, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), *args],
            cwd=PROJECT, capture_output=True, text=True, timeout=60
        )

    def resume(self, tag: str) -> subprocess.CompletedProcess[str]:
        return self.run_script(
            PACKAGE / "release.ps1", "-ReleaseVersion", tag[1:],
            "-ReleaseDir", str(self.releases / tag),
            "-InputRoot", str(self.releases / "inputs" / tag),
            "-GpgPath", str(self.fixture.root / "must-not-access-gpg.exe"),
        )

    def publish(self, tag: str) -> subprocess.CompletedProcess[str]:
        return self.run_script(
            PUBLISHER, "-ReleaseRoot", str(self.releases),
            "-ReleaseTag", tag, "-RemoteUrl", str(self.remote),
        )

    def assert_rejected(self, result: subprocess.CompletedProcess[str], message: str) -> None:
        self.assertNotEqual(0, result.returncode, result.stdout)
        self.assertIn(message, result.stdout + result.stderr)

    def test_publisher_refuses_unsigned_workspace_without_writing_remote_refs(self) -> None:
        tag, _ = self.make_workspace_v1()
        self.assert_rejected(self.publish(tag), "Finish local signing")
        self.assertEqual("", self.git("for-each-ref", repo=self.remote))

    def test_release_and_mirror_refuse_a_workspace_during_promotion(self) -> None:
        tag, _ = self.make_workspace_v1()
        workspace = self.releases / tag
        backup = workspace / ("github-previous-" + "a" * 32)
        (workspace / "github").rename(backup)
        lock_path = workspace.with_suffix(workspace.suffix + ".lock")
        environment = {**os.environ, "ALIS_FIXTURE_LOCK_PATH": str(lock_path)}
        with subprocess.Popen(
            ["powershell.exe", "-NoProfile", "-Command",
             "$stream = [IO.File]::Open($env:ALIS_FIXTURE_LOCK_PATH, 'OpenOrCreate', 'ReadWrite', 'None'); "
             "try { [Console]::WriteLine('held'); [void][Console]::ReadLine() } finally { $stream.Dispose() }"],
            env=environment, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
        ) as holder:
            try:
                self.assertEqual("held", holder.stdout.readline().strip())
                self.assert_rejected(self.resume(tag), "Release workspace is busy")
                self.assert_rejected(self.publish(tag), "Release workspace is busy")
                self.assertTrue(backup.is_dir())
                self.assertFalse((workspace / "github").exists())
                self.assertEqual("", self.git("for-each-ref", repo=self.remote))
            finally:
                holder.communicate("\n", timeout=15)
        self.assert_rejected(self.resume(tag), "GPG executable was not found")
        self.assertFalse(backup.exists())

    def test_approved_game_with_checksum_only_can_retry_signing(self) -> None:
        tag, _ = self.make_workspace_v1()
        workspace = self.releases / tag
        github = workspace / "github"
        v1.MODULE.approve_release(github, approve=True)
        manifest = workspace / "game/Verification/SHA256SUMS.txt"
        manifest.parent.mkdir()
        original = b"interrupted checksum file\n"
        manifest.write_bytes(original)
        self.assert_rejected(self.resume(tag), "GPG executable was not found")
        self.assertEqual(original, manifest.read_bytes())
        self.assert_rejected(self.publish(tag), "Finish local signing")
        self.assertEqual("", self.git("for-each-ref", repo=self.remote))

        signature = manifest.with_suffix(".txt.asc")
        manifest.rename(signature)
        self.assert_rejected(self.resume(tag), "Game projection contains an incomplete signing result")
        self.assertEqual(original, signature.read_bytes())

    def test_signing_uses_local_tag_and_failed_signing_cannot_publish(self) -> None:
        first = self.make_workspace_v1()
        second = self.make_workspace_v2(first[1])
        for tag, candidate in (first, second):
            with self.subTest(tag=tag):
                git_dir = self.releases / tag / "github"
                manifest = git_dir / "release_manifest.json"
                before = manifest.read_bytes()
                tag_ref = f"refs/tags/{tag}"
                original_tag = self.git("rev-parse", tag_ref, repo=candidate)

                self.git("commit", "--allow-empty", "-q", "-m", "same tree, wrong commit", repo=candidate)
                wrong = self.git("rev-parse", "HEAD", repo=candidate)
                self.git("update-ref", tag_ref, wrong, repo=candidate)
                self.assert_rejected(self.resume(tag), f"Reviewed public tag {tag} commit mismatch")
                self.assertEqual(before, manifest.read_bytes())
                self.assertFalse((git_dir / "release-rights-review.json").exists())

                self.git("update-ref", tag_ref, original_tag, repo=candidate)
                tracked = candidate / "tracked.txt"
                tracked.write_text("branch advanced\n", encoding="ascii")
                self.git("add", "tracked.txt", repo=candidate)
                self.git("commit", "-q", "-m", "advance branch independently", repo=candidate)
                wrong_tree = json.loads(before)
                wrong_tree["public_source"]["tree"] = self.git("rev-parse", "HEAD^{tree}", repo=candidate)
                manifest.write_text(json.dumps(wrong_tree), encoding="utf-8")
                self.assert_rejected(self.resume(tag), f"Reviewed public tag {tag} tree mismatch")
                self.assertFalse((git_dir / "release-rights-review.json").exists())
                manifest.write_bytes(before)
                self.assert_rejected(self.resume(tag), "GPG executable was not found")
                self.assertEqual("ready_for_signature", v1.MODULE.read_json(manifest)["status"])
                self.assertFalse((git_dir / "SHA256SUMS.txt.asc").exists())
                self.assert_rejected(self.publish(tag), "Finish local signing")
                self.assertEqual("", self.git("for-each-ref", repo=self.remote))

                approved = manifest.read_bytes()
                self.git("update-ref", "-d", tag_ref, repo=candidate)
                self.assert_rejected(self.resume(tag), tag_ref)
                self.assertEqual(approved, manifest.read_bytes())

