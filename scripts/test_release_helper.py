"""Unit tests for scripts/pio_version.py and scripts/release_helper.py."""

from __future__ import annotations

import hashlib
import json
import pathlib
import tempfile
import unittest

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


if __name__ == "__main__":
    unittest.main()
