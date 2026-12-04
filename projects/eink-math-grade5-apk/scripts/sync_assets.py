#!/usr/bin/env python3
"""Sync HTML5 frontend assets into Android assets/www/ for KidsMathGrade5.

Usage:
    python3 projects/eink-math-grade5-apk/scripts/sync_assets.py
"""

from __future__ import annotations

import shutil
from pathlib import Path

PROJECT_DIR = Path(__file__).resolve().parent.parent
WEB_DIR = PROJECT_DIR / "web"
ASSETS_WWW_DIR = PROJECT_DIR / "android" / "app" / "src" / "main" / "assets" / "www"


def sync() -> None:
    if ASSETS_WWW_DIR.exists():
        shutil.rmtree(ASSETS_WWW_DIR)
    shutil.copytree(WEB_DIR, ASSETS_WWW_DIR)
    print(f"[sync_assets] Synced math web assets -> {ASSETS_WWW_DIR}")


if __name__ == "__main__":
    sync()
