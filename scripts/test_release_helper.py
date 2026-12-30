"""Unit tests for scripts/pio_version.py and scripts/release_helper.py."""

from __future__ import annotations

import hashlib
import io
import json
import pathlib
import tempfile
import unittest
from unittest import mock

import pio_version
import release_helper


class PioVersionTests(unittest.TestCase):
    def test_defaults_and_strips_v_prefix(self) -> None:
        self.assertEqual(pio_version.resolve_version(""), "0.1.0-dev")
        self.assertEqual(pio_version.resolve_version("v1.2.3"), "1.2.3")
        self.assertEqual(pio_version.resolve_version("0.2.0-rc.1"), "0.2.0-rc.1")

    def test_rejects_invalid_chars(self) -> None:
        with self.assertRaises(ValueError):
            pio_version.resolve_version('1.0.0"bad')
        with self.assertRaises(ValueError):
            pio_version.resolve_version("1.0.0 space")


class ReleaseHelperTests(unittest.TestCase):
    def test_compute_next_version_bumps(self) -> None:
        tags = ["v0.1.0", "v0.1.3", "v0.2.0-rc.1", "not-a-tag"]
        self.assertEqual(
            release_helper.compute_next_version("fix", tags),
            {"version": "0.1.4", "tag": "v0.1.4", "prerelease": False},
        )
        self.assertEqual(
            release_helper.compute_next_version("release", tags),
            {"version": "0.2.0", "tag": "v0.2.0", "prerelease": False},
        )
        self.assertEqual(
            release_helper.compute_next_version("major", tags),
            {"version": "1.0.0", "tag": "v1.0.0", "prerelease": False},
        )
        self.assertEqual(
            release_helper.compute_next_version("fix", []),
            {"version": "0.0.1", "tag": "v0.0.1", "prerelease": False},
        )

    def test_custom_version_and_validation(self) -> None:
        self.assertEqual(
            release_helper.compute_next_version("custom", [], "v0.3.0-rc.2"),
            {"version": "0.3.0-rc.2", "tag": "v0.3.0-rc.2", "prerelease": True},
        )
        with self.assertRaises(ValueError):
            release_helper.compute_next_version("custom", [], "")
        with self.assertRaises(ValueError):
            release_helper.compute_next_version("custom", [], "v01.2.3")
        with self.assertRaises(ValueError):
            release_helper.compute_next_version("custom", [], "1.2.3-rc.01")
        with self.assertRaises(ValueError):
            release_helper.compute_next_version("invalid", [])

    def test_summarize_notes_sanitizes_and_truncates(self) -> None:
        self.assertEqual(release_helper.summarize_notes([]), "Maintenance release")
        self.assertEqual(
            release_helper.summarize_notes(["fix: reconnect\nbackoff", "feat: OTA tab"]),
            "fix: reconnect backoff; feat: OTA tab",
        )
        long_text = release_helper.summarize_notes(["a" * 250], max_len=50)
        self.assertLessEqual(len(long_text), 50)
        self.assertTrue(long_text.endswith("..."))

    def test_build_manifest_and_checksums(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            fw = root / "opendraft-esp32-c6-v0.1.1.bin"
            fw_bytes = b"\xe9" + b"\x00" * 127
            fw.write_bytes(fw_bytes)
            extra = root / "opendraft-xiao-nrf52840-v0.1.1.uf2"
            extra.write_bytes(b"UF2DATA")

            manifest_path = root / "manifest.json"
            sums_path = root / "SHA256SUMS.txt"

            manifest = release_helper.build_manifest_and_checksums(
                version="v0.1.1",
                repo="bfarka/opendraft-esp32",
                board="esp32-c6-devkitm-1",
                firmware_path=fw,
                max_bytes=release_helper.DEFAULT_MAX_OTA_BYTES,
                notes="Fix Wi-Fi reconnect\nbackoff",
                published_at="2026-12-30T12:00:00Z",
                manifest_out=manifest_path,
                sha256sums_out=sums_path,
                extra_assets=[extra],
            )

            expected_sha = hashlib.sha256(fw_bytes).hexdigest()
            self.assertEqual(manifest["version"], "0.1.1")
            self.assertEqual(manifest["tag"], "v0.1.1")
            self.assertEqual(manifest["firmwareSize"], len(fw_bytes))
            self.assertEqual(manifest["firmwareSha256"], expected_sha)
            self.assertEqual(
                manifest["firmwareUrl"],
                "https://github.com/bfarka/opendraft-esp32/releases/download/v0.1.1/opendraft-esp32-c6-v0.1.1.bin",
            )
            loaded = json.loads(manifest_path.read_text(encoding="utf-8"))
            self.assertEqual(loaded["schema"], 1)
            self.assertEqual(loaded["notes"], "Fix Wi-Fi reconnect backoff")

            sums = sums_path.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(sums), 2)
            self.assertTrue(sums[0].endswith("opendraft-esp32-c6-v0.1.1.bin"))
            self.assertTrue(sums[1].endswith("opendraft-xiao-nrf52840-v0.1.1.uf2"))

    def test_manifest_rejects_oversize_firmware(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            fw = root / "fw.bin"
            fw.write_bytes(b"12345")
            with self.assertRaises(ValueError):
                release_helper.build_manifest_and_checksums(
                    version="0.1.1",
                    repo="bfarka/opendraft-esp32",
                    board="esp32-c6-devkitm-1",
                    firmware_path=fw,
                    max_bytes=4,
                    notes="Too large",
                    published_at="2026-12-30T12:00:00Z",
                    manifest_out=root / "manifest.json",
                    sha256sums_out=root / "SHA256SUMS.txt",
                    extra_assets=[],
                )

    def test_latest_stable_tag_filters_prereleases_and_excludes(self) -> None:
        tags = ["v0.1.0", "v0.1.3", "v0.2.0-rc.1", "v1.0.0-beta.2", "not-a-tag", ""]
        self.assertEqual(release_helper.latest_stable_tag(tags), "v0.1.3")
        self.assertEqual(release_helper.latest_stable_tag(tags, exclude="v0.1.3"), "v0.1.0")
        self.assertEqual(release_helper.latest_stable_tag(tags, exclude="0.1.3"), "v0.1.0")
        self.assertEqual(
            release_helper.latest_stable_tag(["v0.1.0"], exclude="v0.1.0"), ""
        )
        self.assertEqual(release_helper.latest_stable_tag(["v0.2.0-rc.1"]), "")
        self.assertEqual(release_helper.latest_stable_tag([]), "")
        self.assertEqual(
            release_helper.latest_stable_tag(["v0.1.0", "v0.1.2"], exclude="not-a-tag"),
            "v0.1.2",
        )

    def test_infer_bump_from_commits_categories_and_priority(self) -> None:
        self.assertEqual(
            release_helper.infer_bump_from_commits([]),
            {
                "release_type": "none",
                "commit_count": 0,
                "breaking_count": 0,
                "feat_count": 0,
                "fix_count": 0,
                "deps_count": 0,
                "ignored_count": 0,
            },
        )

        ignored_records = [
            ("docs: update user guide", ""),
            ("test: add unit test", ""),
            ("style: format code", ""),
            ("refactor: clean up parser", ""),
            ("build: tweak Makefile", ""),
            ("ci: adjust cache key", ""),
            ("chore: update template", ""),
            ("chore(ci): bump actions/checkout from 4 to 7", ""),
            ("chore(webui): bump vitest from 2 to 3", ""),
            ("plain non-conventional commit", ""),
            ("", "body ignored"),
        ]
        res_none = release_helper.infer_bump_from_commits(ignored_records)
        self.assertEqual(res_none["release_type"], "none")
        self.assertEqual(res_none["commit_count"], 10)
        self.assertEqual(res_none["ignored_count"], 10)

        for subject in [
            "fix: prevent reconnect loop",
            "perf(ota): reduce copy overhead",
            "revert: undo bad change",
            'Revert "feat: experimental toggle"',
            "chore(deps): bump zephyr from v4.4.0 to v4.4.3",
        ]:
            res = release_helper.infer_bump_from_commits([(subject, "")])
            self.assertEqual(res["release_type"], "fix", msg=subject)

        res_minor = release_helper.infer_bump_from_commits(
            [
                ("fix: wifi retry", ""),
                ("chore(deps): bump pioarduino from 1 to 2", ""),
                ("feat(ota): add update banner", ""),
                ("docs: update spec", ""),
            ]
        )
        self.assertEqual(
            res_minor,
            {
                "release_type": "release",
                "commit_count": 4,
                "breaking_count": 0,
                "feat_count": 1,
                "fix_count": 1,
                "deps_count": 1,
                "ignored_count": 1,
            },
        )

        for record in [
            ("feat!: remove legacy endpoint", ""),
            ("fix(ota)!: change manifest schema", ""),
            ("feat: new config format", "Some details\n\nBREAKING CHANGE: drops v0 keys"),
            ("chore: migrate API", "Footer\nBREAKING-CHANGE: renamed field"),
            ("Update protocol", "BREAKING CHANGE: incompatible frame"),
        ]:
            res = release_helper.infer_bump_from_commits([record])
            self.assertEqual(res["release_type"], "major", msg=record[0])
            self.assertEqual(res["breaking_count"], 1, msg=record[0])

    def test_parse_commit_records_and_cli_subcommands(self) -> None:
        raw = (
            "feat(ota): add updates\x1fLine 1\nLine 2\x1e"
            "chore(deps): bump zephyr\x1f\x1e"
            "\x1e"
            "plain no separator\x1e"
        )
        parsed = release_helper.parse_commit_records(raw)
        self.assertEqual(
            parsed,
            [
                ("feat(ota): add updates", "Line 1\nLine 2"),
                ("chore(deps): bump zephyr", ""),
                ("plain no separator", ""),
            ],
        )

        stdout_latest = io.StringIO()
        with (
            mock.patch("sys.stdin", io.StringIO("v0.1.0\nv0.2.0-rc.1\nv0.1.2\n")),
            mock.patch("sys.stdout", stdout_latest),
        ):
            rc = release_helper.main(
                ["latest-stable-tag", "--exclude", "v0.1.2", "--tags-stdin"]
            )
        self.assertEqual(rc, 0)
        self.assertEqual(stdout_latest.getvalue().strip(), "v0.1.0")

        stdout_empty = io.StringIO()
        with (
            mock.patch("sys.stdin", io.StringIO("v0.1.0-rc.1\n")),
            mock.patch("sys.stdout", stdout_empty),
        ):
            rc = release_helper.main(["latest-stable-tag", "--tags-stdin"])
        self.assertEqual(rc, 0)
        self.assertEqual(stdout_empty.getvalue(), "")

        stdout_infer = io.StringIO()
        with (
            mock.patch("sys.stdin", io.StringIO(raw)),
            mock.patch("sys.stdout", stdout_infer),
        ):
            rc = release_helper.main(["infer-bump", "--records-stdin"])
        self.assertEqual(rc, 0)
        payload = json.loads(stdout_infer.getvalue())
        self.assertEqual(payload["release_type"], "release")
        self.assertEqual(payload["feat_count"], 1)
        self.assertEqual(payload["deps_count"], 1)
        self.assertEqual(payload["ignored_count"], 1)


if __name__ == "__main__":
    unittest.main()
