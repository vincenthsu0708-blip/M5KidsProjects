#!/usr/bin/env python3
"""Sync HTML5 frontend, vocab_grade5.json, and offline TTS audio pack into Android assets/www/.

Usage:
    python3 projects/eink-english-apk/scripts/sync_assets.py
"""

from __future__ import annotations

import shutil
import zipfile
from pathlib import Path

PROJECT_DIR = Path(__file__).resolve().parent.parent
REPO_ROOT = PROJECT_DIR.parent.parent
WEB_DIR = PROJECT_DIR / "web"
ASSETS_WWW_DIR = PROJECT_DIR / "android" / "app" / "src" / "main" / "assets" / "www"
VOCAB_SRC = REPO_ROOT / "projects" / "tab5-english-trainer" / "data" / "vocab_grade5.json"
AUDIO_ZIP = REPO_ROOT / "docs" / "firmware" / "english_trainer" / "english_trainer_sd_pack.zip"


def sync() -> None:
    if ASSETS_WWW_DIR.exists():
        shutil.rmtree(ASSETS_WWW_DIR)
    shutil.copytree(WEB_DIR, ASSETS_WWW_DIR)

    # 1. Copy Grade 5 vocabulary JSON
    data_dir = ASSETS_WWW_DIR / "data"
    data_dir.mkdir(parents=True, exist_ok=True)
    if not VOCAB_SRC.exists():
        raise FileNotFoundError(f"Vocabulary file not found: {VOCAB_SRC}")
    shutil.copy2(VOCAB_SRC, data_dir / "vocab_grade5.json")

    # 2. Extract offline audio files from existing english_trainer_sd_pack.zip
    audio_dir = ASSETS_WWW_DIR / "audio"
    audio_dir.mkdir(parents=True, exist_ok=True)
    extracted = 0
    if AUDIO_ZIP.exists():
        with zipfile.ZipFile(AUDIO_ZIP, "r") as zf:
            for member in zf.infolist():
                if member.is_dir():
                    continue
                if member.filename.startswith("english_trainer/audio/"):
                    fname = Path(member.filename).name
                    if fname.endswith((".wav", ".mp3")):
                        target = audio_dir / fname
                        with zf.open(member) as src, open(target, "wb") as dst:
                            shutil.copyfileobj(src, dst)
                        extracted += 1
        print(f"[sync_assets] Extracted {extracted} offline audio files from {AUDIO_ZIP.name}")
    else:
        print(f"[sync_assets] WARNING: {AUDIO_ZIP} not found; app will use Android TTS fallback.")

    print(f"[sync_assets] Synced web + vocab + audio -> {ASSETS_WWW_DIR}")


if __name__ == "__main__":
    sync()
