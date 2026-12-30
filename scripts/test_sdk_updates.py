"""Offline unit tests for scripts/sdk_updates.py."""

from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))

import sdk_updates  # noqa: E402

SAMPLE_PIO_INI = """[platformio]
default_envs = esp32-c6-devkitm-1

[env:esp32-c6-devkitm-1]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/61.04.00/platform-espressif32.zip
board = esp32-c6-devkitm-1
"""

SAMPLE_WEST_YML = """manifest:
  version: "0.13"

  projects:
    - name: zephyr
      remote: zephyrproject
      revision: v4.4.0
      import:
        name-allowlist:
          - cmsis
          - hal_nordic
    - name: radiant
      remote: winedarksea
      repo-path: RadiANT
      revision: 40bc0587ec92c279978d21233f7c7335cd3bb49f
      path: modules/lib/radiant
"""

SAMPLE_VERSIONS_ENV = "ZEPHYR_SDK_VERSION=1.0.1\n"

SAMPLE_RADIANT_WEST = """# sdk-nrf v3.4.3 imports Zephyr ncs-v3.4.3 (Zephyr 4.4.2).
manifest:
  version: "0.13"
"""


class SdkUpdatesTest(unittest.TestCase):
  def _make_repo(self, tmp: str) -> Path:
    root = Path(tmp)
    (root / "firmware" / "xiao-ant-bridge").mkdir(parents=True)
    (root / "platformio.ini").write_text(SAMPLE_PIO_INI, encoding="utf-8")
    (root / "firmware" / "xiao-ant-bridge" / "west.yml").write_text(
        SAMPLE_WEST_YML, encoding="utf-8"
    )
    (root / "versions.env").write_text(SAMPLE_VERSIONS_ENV, encoding="utf-8")
    return root

  def test_read_pins(self) -> None:
    with tempfile.TemporaryDirectory() as tmp:
      root = self._make_repo(tmp)
      pins = sdk_updates.read_pins(root)
      self.assertEqual(
          pins,
          {
              "pioarduino": "61.04.00",
              "zephyr": "v4.4.0",
              "radiant": "40bc0587ec92c279978d21233f7c7335cd3bb49f",
              "zephyr-sdk": "1.0.1",
          },
      )

  def test_bump_each_sdk_preserves_other_pins(self) -> None:
    with tempfile.TemporaryDirectory() as tmp:
      root = self._make_repo(tmp)
      old, path = sdk_updates.bump_sdk("pioarduino", "62.00.00", root)
      self.assertEqual(old, "61.04.00")
      self.assertEqual(path.name, "platformio.ini")
      self.assertEqual(sdk_updates.read_pins(root)["pioarduino"], "62.00.00")

      old, _ = sdk_updates.bump_sdk("zephyr", "v4.5.1", root)
      self.assertEqual(old, "v4.4.0")
      self.assertEqual(sdk_updates.read_pins(root)["zephyr"], "v4.5.1")
      self.assertEqual(
          sdk_updates.read_pins(root)["radiant"],
          "40bc0587ec92c279978d21233f7c7335cd3bb49f",
      )

      old, _ = sdk_updates.bump_sdk(
          "radiant", "1111111111111111111111111111111111111111", root
      )
      self.assertEqual(old, "40bc0587ec92c279978d21233f7c7335cd3bb49f")
      self.assertEqual(
          sdk_updates.read_pins(root)["radiant"],
          "1111111111111111111111111111111111111111",
      )

      old, _ = sdk_updates.bump_sdk("zephyr-sdk", "1.1.0", root)
      self.assertEqual(old, "1.0.1")
      self.assertEqual(sdk_updates.read_pins(root)["zephyr-sdk"], "1.1.0")

  def test_radiant_baseline_and_compat_warning(self) -> None:
    baseline = sdk_updates._parse_radiant_tested_zephyr(SAMPLE_RADIANT_WEST)
    self.assertEqual(baseline, "Zephyr 4.4.2 (NCS v3.4.3)")
    warn = sdk_updates._zephyr_compat_note("v4.5.1", baseline)
    self.assertIn("differs in minor version", warn)
    ok = sdk_updates._zephyr_compat_note("v4.4.2", baseline)
    self.assertNotIn("differs in minor version", ok)

  def test_build_status_report(self) -> None:
    pins = {
        "pioarduino": "61.04.00",
        "zephyr": "v4.4.0",
        "radiant": "40bc0587ec92c279978d21233f7c7335cd3bb49f",
        "zephyr-sdk": "1.0.1",
    }
    latest = {
        "pioarduino": {"version": "61.04.00", "url": "https://example/p", "note": ""},
        "zephyr": {"version": "v4.5.1", "url": "https://example/z", "note": "minor jump"},
        "radiant": {
            "version": "40bc0587ec92c279978d21233f7c7335cd3bb49f",
            "url": "https://example/r",
            "note": "",
        },
        "zephyr-sdk": {"version": "1.0.1", "url": "https://example/s", "note": ""},
    }
    report = sdk_updates.build_status_report(pins, latest, "Zephyr 4.4.2 (NCS v3.4.3)")
    self.assertEqual([u["sdk"] for u in report["updates"]], ["zephyr"])
    table = sdk_updates.format_markdown_table(report)
    self.assertIn("Update available", table)
    self.assertIn("Up to date", table)

  def test_select_compatible_zephyr_release_holds_back_minor(self) -> None:
    releases = [
        {"tag_name": "v4.5.2-rc1", "prerelease": True, "draft": False, "html_url": "https://u/rc"},
        {"tag_name": "v4.5.1", "prerelease": False, "draft": False, "html_url": "https://u/451"},
        {"tag_name": "v4.4.4", "prerelease": False, "draft": True, "html_url": "https://u/444d"},
        {"tag_name": "v4.4.3", "prerelease": False, "draft": False, "html_url": "https://u/443"},
        {"tag_name": "v4.4.2", "prerelease": False, "draft": False, "html_url": "https://u/442"},
    ]
    tag, url, note = sdk_updates.select_compatible_zephyr_release(
        releases, "Zephyr 4.4.2 (NCS v3.4.3)"
    )
    self.assertEqual(tag, "v4.4.3")
    self.assertEqual(url, "https://u/443")
    self.assertIn("held back", note)
    self.assertIn("v4.5.1", note)

    tag2, _, note2 = sdk_updates.select_compatible_zephyr_release(
        releases, "Zephyr 4.5.0 (NCS v3.5.0)"
    )
    self.assertEqual(tag2, "v4.5.1")
    self.assertNotIn("held back", note2)

    tag3, _, _ = sdk_updates.select_compatible_zephyr_release(releases, None)
    self.assertEqual(tag3, "v4.5.1")


if __name__ == "__main__":
  unittest.main()
