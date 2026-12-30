"""PlatformIO pre-script that injects OPENDRAFT_VERSION from environment."""

from __future__ import annotations

import os
import re

DEFAULT_VERSION = "0.1.0-dev"
VERSION_RE = re.compile(r"^[A-Za-z0-9.+-]+$")


def resolve_version(raw: str | None = None) -> str:
    value = (raw if raw is not None else os.environ.get("OPENDRAFT_VERSION", "")).strip()
    if not value:
        return DEFAULT_VERSION
    if value.startswith("v") and len(value) > 1 and value[1].isdigit():
        value = value[1:]
    if not VERSION_RE.match(value):
        raise ValueError(f"Invalid OPENDRAFT_VERSION: {value!r}")
    return value


def _apply_to_pio_env() -> None:
    if "Import" not in globals():
        return
    Import("env")  # type: ignore[name-defined]  # noqa: F821
    version = resolve_version()
    env.Append(CPPDEFINES=[("OPENDRAFT_VERSION", f'\\"{version}\\"')])  # type: ignore[name-defined]  # noqa: F821


_apply_to_pio_env()
