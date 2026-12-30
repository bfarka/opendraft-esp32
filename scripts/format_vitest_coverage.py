#!/usr/bin/env python3
"""Convert Vitest coverage-summary.json into CI summary JSON & ASCII table."""

from __future__ import annotations

import json
import pathlib
import sys


def convert(src_json: pathlib.Path, dst_json: pathlib.Path, dst_txt: pathlib.Path) -> None:
    data = json.loads(src_json.read_text(encoding="utf-8"))
    total = data.get("total", {})
    lines = total.get("lines", {})
    branches = total.get("branches", {})

    summary = {
        "line_total": int(lines.get("total", 0)),
        "line_covered": int(lines.get("covered", 0)),
        "line_percent": float(lines.get("pct", 0.0)),
        "branch_total": int(branches.get("total", 0)),
        "branch_covered": int(branches.get("covered", 0)),
        "branch_percent": float(branches.get("pct", 0.0)),
    }
    dst_json.parent.mkdir(parents=True, exist_ok=True)
    dst_json.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    rows = []
    for key, metrics in sorted(data.items()):
        if key == "total":
            continue
        rel = key.replace("\\", "/")
        idx = rel.find("webui/src/")
        if idx >= 0:
            rel = rel[idx:]
        ln = metrics.get("lines", {})
        br = metrics.get("branches", {})
        rows.append(
            f"{rel:<44} {int(ln.get('total', 0)):>6} {int(ln.get('covered', 0)):>7} "
            f"{float(ln.get('pct', 0.0)):>6.1f}%  "
            f"{float(br.get('pct', 0.0)):>6.1f}%"
        )

    header = f"{'File':<44} {'Lines':>6} {'Exec':>7} {'Line%':>7}  {'Branch%':>7}"
    sep = "-" * len(header)
    footer = (
        f"{'TOTAL':<44} {summary['line_total']:>6} {summary['line_covered']:>7} "
        f"{summary['line_percent']:>6.1f}%  {summary['branch_percent']:>6.1f}%"
    )
    table = "\n".join([header, sep, *rows, sep, footer]) + "\n"
    dst_txt.write_text(table, encoding="utf-8")


def main() -> int:
    if len(sys.argv) != 4:
        print(
            "usage: format_vitest_coverage.py <vitest-summary.json> <out.json> <out.txt>",
            file=sys.stderr,
        )
        return 1
    convert(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
