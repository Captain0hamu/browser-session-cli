"""Explicit roots for the separate application and verification checkouts."""
import os
from pathlib import Path


VERIFICATION_ROOT = Path(__file__).resolve().parent


def source_root(value=None, required=()):
    value = value or os.environ.get("SESHPEEK_SOURCE_DIR")
    if not value:
        raise SystemExit("Set SESHPEEK_SOURCE_DIR to the application source checkout")
    root = Path(value).expanduser().resolve(strict=True)
    for name in ("release.json", *required):
        if not (root / name).exists():
            raise SystemExit("Application source is missing required input: " + name)
    return root
