#!/usr/bin/env python3
"""Release versioning, notes summarization, manifest, and checksum helper."""

from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import pathlib
import re
import sys

DEFAULT_MAX_OTA_BYTES = 0x1F0000  # 2,031,616 bytes (1,984 KB on no_fs.csv)
MAX_NOTES_LEN = 200
SEMVER_RE = re.compile(r"^v?(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-([0-9A-Za-z.-]+))?$")
CONVENTIONAL_RE = re.compile(r"^([A-Za-z]+)(?:\(([^)]+)\))?(!)?:\s+(.+)$")
BREAKING_FOOTER_RE = re.compile(r"(?m)^BREAKING[ -]CHANGE:\s*")
GITHUB_REVERT_RE = re.compile(r'^Revert\s+"', re.IGNORECASE)


def parse_semver(raw: str) -> tuple[int, int, int, str]:
    m = SEMVER_RE.match(raw.strip())
    if not m:
        raise ValueError(f"Invalid SemVer version/tag: {raw!r}")
    major, minor, patch = int(m.group(1)), int(m.group(2)), int(m.group(3))
    prerelease = m.group(4) or ""
    if prerelease:
        for ident in prerelease.split("."):
            if not ident:
                raise ValueError(f"Empty prerelease identifier in {raw!r}")
            if ident.isdigit() and len(ident) > 1 and ident.startswith("0"):
                raise ValueError(f"Leading zero in numeric prerelease identifier: {raw!r}")
    return major, minor, patch, prerelease


def highest_stable_version(tags: list[str]) -> tuple[int, int, int]:
    best = (0, 0, 0)
    for tag in tags:
        s = tag.strip()
        if not s:
            continue
        try:
            major, minor, patch, pre = parse_semver(s)
        except ValueError:
            continue
        if pre:
            continue
        candidate = (major, minor, patch)
        if candidate > best:
            best = candidate
    return best


def latest_stable_tag(tags: list[str], exclude: str = "") -> str:
    norm_exclude = exclude.strip()
    if norm_exclude:
        try:
            emaj, emin, epat, epre = parse_semver(norm_exclude)
            norm_exclude = f"v{emaj}.{emin}.{epat}" + (f"-{epre}" if epre else "")
        except ValueError:
            pass

    best: tuple[int, int, int] | None = None
    for tag in tags:
        s = tag.strip()
        if not s:
            continue
        try:
            major, minor, patch, pre = parse_semver(s)
        except ValueError:
            continue
        if pre:
            continue
        norm_tag = f"v{major}.{minor}.{patch}"
        if norm_exclude and norm_tag == norm_exclude:
            continue
        candidate = (major, minor, patch)
        if best is None or candidate > best:
            best = candidate

    if best is None:
        return ""
    return f"v{best[0]}.{best[1]}.{best[2]}"


def parse_commit_records(raw: str) -> list[tuple[str, str]]:
    records: list[tuple[str, str]] = []
    for chunk in raw.split("\x1e"):
        if not chunk.strip():
            continue
        if "\x1f" in chunk:
            subject, body = chunk.split("\x1f", 1)
        else:
            subject, body = chunk, ""
        subject = subject.strip()
        if not subject:
            continue
        records.append((subject, body.strip()))
    return records


def infer_bump_from_commits(records: list[tuple[str, str]]) -> dict[str, object]:
    commit_count = 0
    breaking_count = 0
    feat_count = 0
    fix_count = 0
    deps_count = 0
    ignored_count = 0

    for subject, body in records:
        clean_subject = subject.strip()
        if not clean_subject:
            continue
        commit_count += 1
        has_breaking_footer = bool(BREAKING_FOOTER_RE.search(body))

        match = CONVENTIONAL_RE.match(clean_subject)
        if match:
            ctype = match.group(1).lower()
            scope = (match.group(2) or "").strip().lower()
            bang = bool(match.group(3))
            if bang or has_breaking_footer:
                breaking_count += 1
            elif ctype == "feat":
                feat_count += 1
            elif ctype in {"fix", "perf", "revert"}:
                fix_count += 1
            elif ctype == "chore" and scope == "deps":
                deps_count += 1
            else:
                ignored_count += 1
        else:
            if has_breaking_footer:
                breaking_count += 1
            elif GITHUB_REVERT_RE.match(clean_subject):
                fix_count += 1
            else:
                ignored_count += 1

    if breaking_count > 0:
        release_type = "major"
    elif feat_count > 0:
        release_type = "release"
    elif fix_count > 0 or deps_count > 0:
        release_type = "fix"
    else:
        release_type = "none"

    return {
        "release_type": release_type,
        "commit_count": commit_count,
        "breaking_count": breaking_count,
        "feat_count": feat_count,
        "fix_count": fix_count,
        "deps_count": deps_count,
        "ignored_count": ignored_count,
    }


def compute_next_version(
    release_type: str,
    tags: list[str],
    custom_version: str = "",
) -> dict[str, object]:
    rtype = release_type.strip().lower()
    if rtype == "custom":
        if not custom_version.strip():
            raise ValueError("--custom-version is required when release_type=custom")
        major, minor, patch, pre = parse_semver(custom_version)
        version = f"{major}.{minor}.{patch}" + (f"-{pre}" if pre else "")
        return {"version": version, "tag": f"v{version}", "prerelease": bool(pre)}

    major, minor, patch = highest_stable_version(tags)
    if rtype == "fix":
        patch += 1
    elif rtype == "release":
        minor += 1
        patch = 0
    elif rtype == "major":
        major += 1
        minor = 0
        patch = 0
    else:
        raise ValueError(f"Unsupported release_type: {release_type!r}")

    version = f"{major}.{minor}.{patch}"
    return {"version": version, "tag": f"v{version}", "prerelease": False}


def sanitize_notes(raw: str, max_len: int = MAX_NOTES_LEN) -> str:
    # Keep printable ASCII single-line text so manifest.json stays compact and safe.
    cleaned = re.sub(r"\s+", " ", raw.strip())
    ascii_safe = "".join(ch if 0x20 <= ord(ch) <= 0x7E else " " for ch in cleaned)
    ascii_safe = re.sub(r"\s+", " ", ascii_safe).strip()
    if len(ascii_safe) <= max_len:
        return ascii_safe
    return ascii_safe[: max_len - 3].rstrip() + "..."


def summarize_notes(subjects: list[str], max_len: int = MAX_NOTES_LEN) -> str:
    items = [sanitize_notes(line, max_len) for line in subjects if line.strip()]
    items = [item for item in items if item]
    if not items:
        return "Maintenance release"
    return sanitize_notes("; ".join(items), max_len)


def sha256_file(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as fh:
        while True:
            chunk = fh.read(65536)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest()


def build_manifest_and_checksums(
    version: str,
    repo: str,
    board: str,
    firmware_path: pathlib.Path,
    max_bytes: int,
    notes: str,
    published_at: str | None,
    manifest_out: pathlib.Path,
    sha256sums_out: pathlib.Path,
    extra_assets: list[pathlib.Path],
) -> dict[str, object]:
    major, minor, patch, pre = parse_semver(version)
    clean_version = f"{major}.{minor}.{patch}" + (f"-{pre}" if pre else "")
    tag = f"v{clean_version}"

    if not firmware_path.is_file():
        raise FileNotFoundError(f"Firmware binary not found: {firmware_path}")
    fw_size = firmware_path.stat().st_size
    if fw_size <= 0:
        raise ValueError(f"Firmware binary is empty: {firmware_path}")
    if fw_size > max_bytes:
        raise ValueError(
            f"Firmware binary ({fw_size} bytes) exceeds OTA partition limit ({max_bytes} bytes)"
        )

    fw_sha = sha256_file(firmware_path)
    ts = published_at or dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    manifest: dict[str, object] = {
        "schema": 1,
        "version": clean_version,
        "tag": tag,
        "board": board,
        "publishedAt": ts,
        "firmwareUrl": f"https://github.com/{repo}/releases/download/{tag}/{firmware_path.name}",
        "firmwareSize": fw_size,
        "firmwareSha256": fw_sha,
        "releaseUrl": f"https://github.com/{repo}/releases/tag/{tag}",
        "notes": sanitize_notes(notes) or f"Release {tag}",
    }

    manifest_out.parent.mkdir(parents=True, exist_ok=True)
    manifest_text = json.dumps(manifest, indent=2) + "\n"
    if len(manifest_text.encode("utf-8")) > 2048:
        raise ValueError("Generated manifest.json exceeds 2048-byte ESP32 parser limit")
    manifest_out.write_text(manifest_text, encoding="utf-8")

    checksum_lines = [f"{fw_sha}  {firmware_path.name}"]
    for asset in extra_assets:
        if not asset.is_file():
            raise FileNotFoundError(f"Extra release asset not found: {asset}")
        checksum_lines.append(f"{sha256_file(asset)}  {asset.name}")

    sha256sums_out.parent.mkdir(parents=True, exist_ok=True)
    sha256sums_out.write_text("\n".join(checksum_lines) + "\n", encoding="utf-8")
    return manifest


def _cmd_latest_stable_tag(args: argparse.Namespace) -> int:
    tags = sys.stdin.read().splitlines() if args.tags_stdin else []
    tag = latest_stable_tag(tags, exclude=args.exclude)
    if tag:
        print(tag)
    return 0


def _cmd_infer_bump(args: argparse.Namespace) -> int:
    raw = sys.stdin.read() if args.records_stdin else ""
    result = infer_bump_from_commits(parse_commit_records(raw))
    print(json.dumps(result))
    return 0


def _cmd_next_version(args: argparse.Namespace) -> int:
    tags: list[str] = []
    if args.latest_tag:
        tags.append(args.latest_tag)
    if args.tags_stdin:
        tags.extend(sys.stdin.read().splitlines())
    result = compute_next_version(args.release_type, tags, args.custom_version)
    print(json.dumps(result))
    return 0


def _cmd_summarize_notes(args: argparse.Namespace) -> int:
    lines = sys.stdin.read().splitlines()
    print(summarize_notes(lines, args.max_len))
    return 0


def _cmd_manifest(args: argparse.Namespace) -> int:
    manifest = build_manifest_and_checksums(
        version=args.version,
        repo=args.repo,
        board=args.board,
        firmware_path=pathlib.Path(args.firmware),
        max_bytes=args.max_bytes,
        notes=args.notes,
        published_at=args.published_at or None,
        manifest_out=pathlib.Path(args.out),
        sha256sums_out=pathlib.Path(args.sha256sums_out),
        extra_assets=[pathlib.Path(p) for p in args.extra_asset],
    )
    print(json.dumps(manifest))
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    p_latest = sub.add_parser("latest-stable-tag", help="Find highest stable SemVer tag")
    p_latest.add_argument("--exclude", default="")
    p_latest.add_argument("--tags-stdin", action="store_true")
    p_latest.set_defaults(func=_cmd_latest_stable_tag)

    p_infer = sub.add_parser(
        "infer-bump", help="Infer SemVer bump type from Conventional Commits"
    )
    p_infer.add_argument("--records-stdin", action="store_true")
    p_infer.set_defaults(func=_cmd_infer_bump)

    p_next = sub.add_parser("next-version", help="Compute next SemVer version/tag")
    p_next.add_argument("--release-type", required=True, choices=["fix", "release", "major", "custom"])
    p_next.add_argument("--custom-version", default="")
    p_next.add_argument("--latest-tag", default="")
    p_next.add_argument("--tags-stdin", action="store_true")
    p_next.set_defaults(func=_cmd_next_version)

    p_notes = sub.add_parser("summarize-notes", help="Summarize git commit subjects for manifest.json")
    p_notes.add_argument("--max-len", type=int, default=MAX_NOTES_LEN)
    p_notes.set_defaults(func=_cmd_summarize_notes)

    p_manifest = sub.add_parser("manifest", help="Generate manifest.json and SHA256SUMS.txt")
    p_manifest.add_argument("--version", required=True)
    p_manifest.add_argument("--repo", required=True)
    p_manifest.add_argument("--board", required=True)
    p_manifest.add_argument("--firmware", required=True)
    p_manifest.add_argument("--max-bytes", type=int, default=DEFAULT_MAX_OTA_BYTES)
    p_manifest.add_argument("--notes", default="")
    p_manifest.add_argument("--published-at", default="")
    p_manifest.add_argument("--out", required=True)
    p_manifest.add_argument("--sha256sums-out", required=True)
    p_manifest.add_argument("--extra-asset", action="append", default=[])
    p_manifest.set_defaults(func=_cmd_manifest)

    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
