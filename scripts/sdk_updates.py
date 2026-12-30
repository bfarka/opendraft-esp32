#!/usr/bin/env python3
"""Check and bump pinned embedded SDK versions for opendraft-esp32."""

from __future__ import annotations

import argparse
import base64
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from typing import Any
import urllib.error
import urllib.request

ROOT = Path(__file__).resolve().parent.parent
PLATFORMIO_INI = ROOT / "platformio.ini"
WEST_YML = ROOT / "firmware" / "xiao-ant-bridge" / "west.yml"
VERSIONS_ENV = ROOT / "versions.env"

PIOARDUINO_RE = re.compile(
    r"(https://github\.com/pioarduino/platform-espressif32/releases/download/)([^/\s]+)(/platform-espressif32\.zip)"
)
ZEPHYR_SDK_RE = re.compile(r"^(ZEPHYR_SDK_VERSION=)([^\s#]+)", re.MULTILINE)


def _west_revision_re(project_name: str) -> re.Pattern[str]:
  return re.compile(
      rf"(-\s+name:\s+{re.escape(project_name)}\b.*?^\s+revision:\s+)([^\s#]+)",
      re.MULTILINE | re.DOTALL,
  )


def read_pins(root: Path = ROOT) -> dict[str, str]:
  pio_text = (root / "platformio.ini").read_text(encoding="utf-8")
  west_text = (root / "firmware" / "xiao-ant-bridge" / "west.yml").read_text(encoding="utf-8")
  env_text = (root / "versions.env").read_text(encoding="utf-8")

  pio_m = PIOARDUINO_RE.search(pio_text)
  zephyr_m = _west_revision_re("zephyr").search(west_text)
  radiant_m = _west_revision_re("radiant").search(west_text)
  sdk_m = ZEPHYR_SDK_RE.search(env_text)

  missing = [
      name
      for name, match in [
          ("pioarduino", pio_m),
          ("zephyr", zephyr_m),
          ("radiant", radiant_m),
          ("zephyr-sdk", sdk_m),
      ]
      if match is None
  ]
  if missing:
    raise RuntimeError(f"Could not locate pinned versions for: {', '.join(missing)}")

  return {
      "pioarduino": pio_m.group(2),  # type: ignore[union-attr]
      "zephyr": zephyr_m.group(2),  # type: ignore[union-attr]
      "radiant": radiant_m.group(2),  # type: ignore[union-attr]
      "zephyr-sdk": sdk_m.group(2),  # type: ignore[union-attr]
  }


def _short_version(sdk: str, version: str) -> str:
  if sdk == "radiant" and len(version) > 12:
    return version[:7]
  return version


def _parse_radiant_tested_zephyr(west_yml_text: str) -> str | None:
  zephyr_m = re.search(r"Zephyr\s+(\d+\.\d+\.\d+)", west_yml_text)
  ncs_m = re.search(r"sdk-nrf\s+(v\d+\.\d+\.\d+)", west_yml_text)
  if zephyr_m and ncs_m:
    return f"Zephyr {zephyr_m.group(1)} (NCS {ncs_m.group(1)})"
  if zephyr_m:
    return f"Zephyr {zephyr_m.group(1)}"
  return None


def _version_tuple(tag: str) -> tuple[int, ...] | None:
  m = re.search(r"(\d+)\.(\d+)(?:\.(\d+))?", tag)
  if not m:
    return None
  return tuple(int(x) for x in m.groups() if x is not None)


def _zephyr_compat_note(latest_zephyr: str, radiant_baseline: str | None) -> str:
  if not radiant_baseline:
    return ""
  latest_t = _version_tuple(latest_zephyr)
  base_t = _version_tuple(radiant_baseline)
  if latest_t and base_t and latest_t[:2] != base_t[:2]:
    return (
        f"⚠ Upstream {latest_zephyr} differs in minor version from RadiANT's tested baseline "
        f"({radiant_baseline}); verify build & live radio."
    )
  return f"RadiANT tested baseline: {radiant_baseline}."


def _get_github_token() -> str | None:
  token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN")
  if token:
    return token.strip()
  try:
    res = subprocess.run(
        ["gh", "auth", "token"],
        capture_output=True,
        text=True,
        timeout=5,
        check=False,
    )
    if res.returncode == 0 and res.stdout.strip():
      return res.stdout.strip()
  except (OSError, subprocess.SubprocessError):
    pass
  return None


def github_get_json(api_path: str, token: str | None = None) -> Any:
  url = f"https://api.github.com/{api_path.lstrip('/')}"
  headers = {
      "Accept": "application/vnd.github+json",
      "User-Agent": "opendraft-esp32-sdk-updater",
  }
  if token:
    headers["Authorization"] = f"Bearer {token}"
  req = urllib.request.Request(url, headers=headers)
  try:
    with urllib.request.urlopen(req, timeout=20) as resp:
      return json.loads(resp.read().decode("utf-8"))
  except urllib.error.HTTPError as exc:
    raise RuntimeError(f"GitHub API error {exc.code} for {url}: {exc.reason}") from exc


def select_compatible_zephyr_release(
    releases: list[dict[str, Any]],
    radiant_baseline: str | None,
) -> tuple[str, str, str]:
  """Select the latest stable Zephyr release matching RadiANT's tested minor line."""
  stable: list[tuple[tuple[int, ...], dict[str, Any]]] = []
  for rel in releases:
    if rel.get("draft") or rel.get("prerelease"):
      continue
    tag = rel.get("tag_name", "")
    ver = _version_tuple(tag)
    if ver is None or len(ver) < 2:
      continue
    stable.append((ver, rel))

  if not stable:
    raise RuntimeError("No stable Zephyr releases found")

  stable.sort(key=lambda pair: pair[0], reverse=True)
  upstream_ver, upstream_rel = stable[0]
  upstream_tag = upstream_rel["tag_name"]

  selected_ver, selected_rel = upstream_ver, upstream_rel
  base_ver = _version_tuple(radiant_baseline) if radiant_baseline else None
  if base_ver and len(base_ver) >= 2:
    matching = [pair for pair in stable if pair[0][:2] == base_ver[:2]]
    if matching:
      selected_ver, selected_rel = matching[0]

  selected_tag = selected_rel["tag_name"]
  selected_url = selected_rel.get(
      "html_url", f"https://github.com/zephyrproject-rtos/zephyr/releases/tag/{selected_tag}"
  )

  if not radiant_baseline:
    note = _zephyr_compat_note(selected_tag, None)
  elif selected_tag != upstream_tag:
    minor_line = f"{selected_ver[0]}.{selected_ver[1]}.x"
    note = (
        f"Compatible with RadiANT ({radiant_baseline}); upstream {upstream_tag} held back "
        f"until RadiANT moves past {minor_line}."
    )
  else:
    note = f"Compatible with RadiANT ({radiant_baseline})."

  return selected_tag, selected_url, note


def fetch_latest_info(token: str | None = None) -> tuple[dict[str, dict[str, str]], str | None]:
  pio_rel = github_get_json("repos/pioarduino/platform-espressif32/releases/latest", token)
  pio_tag = pio_rel["tag_name"]
  pio_url = pio_rel.get("html_url", f"https://github.com/pioarduino/platform-espressif32/releases/tag/{pio_tag}")
  pio_zip_ok = any(a.get("name", "").endswith(".zip") for a in pio_rel.get("assets", []))
  pio_note = pio_rel.get("name", "")
  if not pio_zip_ok:
    pio_note = f"{pio_note} (warning: no .zip asset found)".strip()

  rad_commit = github_get_json("repos/winedarksea/RadiANT/commits/master", token)
  rad_sha = rad_commit["sha"]
  rad_date = rad_commit["commit"]["committer"]["date"][:10]
  rad_msg = rad_commit["commit"]["message"].splitlines()[0]
  rad_url = rad_commit.get("html_url", f"https://github.com/winedarksea/RadiANT/commit/{rad_sha}")

  rad_west_obj = github_get_json("repos/winedarksea/RadiANT/contents/west.yml", token)
  rad_west_text = base64.b64decode(rad_west_obj["content"]).decode("utf-8")
  radiant_baseline = _parse_radiant_tested_zephyr(rad_west_text)

  zephyr_releases = github_get_json("repos/zephyrproject-rtos/zephyr/releases?per_page=30", token)
  zephyr_tag, zephyr_url, zephyr_note = select_compatible_zephyr_release(
      zephyr_releases, radiant_baseline
  )

  sdk_rel = github_get_json("repos/zephyrproject-rtos/sdk-ng/releases/latest", token)
  sdk_tag = sdk_rel["tag_name"]
  sdk_ver = sdk_tag.lstrip("v")
  sdk_url = sdk_rel.get("html_url", f"https://github.com/zephyrproject-rtos/sdk-ng/releases/tag/{sdk_tag}")

  latest = {
      "pioarduino": {"version": pio_tag, "url": pio_url, "note": pio_note},
      "radiant": {
          "version": rad_sha,
          "url": rad_url,
          "note": f"{rad_date}: {rad_msg}",
      },
      "zephyr": {
          "version": zephyr_tag,
          "url": zephyr_url,
          "note": zephyr_note,
      },
      "zephyr-sdk": {
          "version": sdk_ver,
          "url": sdk_url,
          "note": "Check compatibility with pinned Zephyr version.",
      },
  }
  return latest, radiant_baseline


def build_status_report(
    pins: dict[str, str],
    latest: dict[str, dict[str, str]],
    radiant_baseline: str | None,
) -> dict[str, Any]:
  sdks = []
  updates = []
  for sdk in ("pioarduino", "zephyr", "radiant", "zephyr-sdk"):
    cur = pins[sdk]
    info = latest[sdk]
    new = info["version"]
    outdated = cur != new
    entry = {
        "sdk": sdk,
        "current": cur,
        "current_short": _short_version(sdk, cur),
        "latest": new,
        "latest_short": _short_version(sdk, new),
        "status": "update-available" if outdated else "up-to-date",
        "url": info["url"],
        "note": info["note"],
    }
    sdks.append(entry)
    if outdated:
      updates.append(entry)
  return {
      "radiant_tested_zephyr": radiant_baseline,
      "sdks": sdks,
      "updates": updates,
  }


def format_markdown_table(report: dict[str, Any]) -> str:
  lines = [
      "| SDK | Current | Latest | Status | Notes |",
      "| --- | --- | --- | --- | --- |",
  ]
  for item in report["sdks"]:
    status = "Update available" if item["status"] == "update-available" else "Up to date"
    note = item["note"].replace("|", "\\|")
    lines.append(
        f"| `{item['sdk']}` | `{item['current_short']}` | "
        f"[`{item['latest_short']}`]({item['url']}) | {status} | {note} |"
    )
  if report.get("radiant_tested_zephyr"):
    lines.append("")
    lines.append(f"> RadiANT's upstream `west.yml` tested baseline: **{report['radiant_tested_zephyr']}**.")
  return "\n".join(lines)


def bump_sdk(sdk: str, new_version: str, root: Path = ROOT) -> tuple[str, Path]:
  if sdk == "pioarduino":
    target = root / "platformio.ini"
    text = target.read_text(encoding="utf-8")
    m = PIOARDUINO_RE.search(text)
    if not m:
      raise RuntimeError("pioarduino pin not found in platformio.ini")
    old = m.group(2)
    updated = PIOARDUINO_RE.sub(rf"\g<1>{new_version}\g<3>", text, count=1)
  elif sdk in ("zephyr", "radiant"):
    target = root / "firmware" / "xiao-ant-bridge" / "west.yml"
    text = target.read_text(encoding="utf-8")
    pattern = _west_revision_re(sdk)
    m = pattern.search(text)
    if not m:
      raise RuntimeError(f"{sdk} pin not found in west.yml")
    old = m.group(2)
    updated = pattern.sub(rf"\g<1>{new_version}", text, count=1)
  elif sdk == "zephyr-sdk":
    target = root / "versions.env"
    text = target.read_text(encoding="utf-8")
    m = ZEPHYR_SDK_RE.search(text)
    if not m:
      raise RuntimeError("ZEPHYR_SDK_VERSION not found in versions.env")
    old = m.group(2)
    updated = ZEPHYR_SDK_RE.sub(rf"\g<1>{new_version}", text, count=1)
  else:
    raise ValueError(f"Unsupported SDK: {sdk}")

  target.write_text(updated, encoding="utf-8")
  return old, target


def _write_pr_body(
    path: Path,
    sdk: str,
    old_version: str,
    new_version: str,
    target_rel: str,
    url: str = "",
    note: str = "",
) -> None:
  old_s = _short_version(sdk, old_version)
  new_s = _short_version(sdk, new_version)
  lines = [
      f"Automated SDK version bump for **`{sdk}`**: `{old_s}` → `{new_s}`.",
      "",
      f"- **Updated file:** `{target_rel}`",
  ]
  if url:
    lines.append(f"- **Upstream reference:** {url}")
  if note:
    lines.append(f"- **Notes:** {note}")
  lines.extend(
      [
          "",
          "### Verification Checklist",
          "- [ ] PR Quality Guard CI (`lint`, `esp32-c6`, `xiao-nrf52840`) passed",
          "- [ ] Review Flash/RAM usage and any release notes for breaking changes",
          "- [ ] Hardware smoke check (once boards are wired) for major ESP-IDF / Zephyr / RadiANT updates",
      ]
  )
  path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
  parser = argparse.ArgumentParser(description=__doc__)
  sub = parser.add_subparsers(dest="cmd", required=True)

  p_check = sub.add_parser("check", help="Check pinned SDK versions against upstream")
  p_check.add_argument("--json", action="store_true", help="Output JSON report")

  p_bump = sub.add_parser("bump", help="Bump a single pinned SDK version")
  p_bump.add_argument("sdk", choices=("pioarduino", "zephyr", "radiant", "zephyr-sdk"))
  p_bump.add_argument("--version", required=True, dest="new_version")
  p_bump.add_argument("--pr-body-out", type=Path, default=None)
  p_bump.add_argument("--url", default="")
  p_bump.add_argument("--note", default="")

  args = parser.parse_args(argv)

  if args.cmd == "check":
    pins = read_pins()
    token = _get_github_token()
    latest, baseline = fetch_latest_info(token=token)
    report = build_status_report(pins, latest, baseline)
    if args.json:
      print(json.dumps(report, indent=2))
    else:
      print(format_markdown_table(report))
    return 0

  if args.cmd == "bump":
    old, target = bump_sdk(args.sdk, args.new_version)
    rel = target.relative_to(ROOT).as_posix()
    if args.pr_body_out is not None:
      _write_pr_body(
          args.pr_body_out,
          args.sdk,
          old,
          args.new_version,
          rel,
          url=args.url,
          note=args.note,
      )
    print(f"Bumped {args.sdk} in {rel}: {old} -> {args.new_version}")
    return 0

  return 1


if __name__ == "__main__":
  sys.exit(main())
