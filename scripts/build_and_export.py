#!/usr/bin/env python3
"""Build M5KidsProjects firmwares and export binaries + manifests to docs/firmware/.

Outputs per target:
  1. <app>_<device>.bin         -> Pure app firmware.bin for M5Launcher (SD card / OTA)
  2. <app>_<device>_merged.bin  -> Full 0x0 merged flash image for ESP Web Tools / esptool-js
  3. manifest_<app>_<device>.json -> ESP Web Tools manifest
And updates docs/firmware/catalog.json for the GitHub Pages portal.
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DOCS_FIRMWARE_DIR = REPO_ROOT / "docs" / "firmware"

APPS = [
    {
        "id": "intercom",
        "name": "親子視訊對講機 (Intercom)",
        "description": "CoreS3 與 Tab5 雙向 PTT 語音＋即時視訊對講機，支援 SoftAP 直連與區網 Wi-Fi。",
        "icon": "📞",
        "targets": [
            {
                "device": "cores3",
                "device_name": "M5Stack CoreS3",
                "chip_family": "ESP32-S3",
                "project_dir": "projects/cores3-intercom/cores3",
                "env": "cores3",
                "sd_filename": "Intercom_CoreS3.bin",
            },
            {
                "device": "tab5",
                "device_name": "M5Stack Tab5",
                "chip_family": "ESP32-P4",
                "project_dir": "projects/cores3-intercom/tab5",
                "env": "tab5",
                "sd_filename": "Intercom_Tab5.bin",
            },
        ],
    },
    {
        "id": "english_trainer",
        "name": "國小五年級英文單字樂園",
        "description": "對齊教育部 108 課綱小五 160 核心單字（10 主題）：仿 Duolingo 單字卡複習、標準/0.75x慢速真人發音、聽音選字、中英配對、例句選詞與字母拼字填空。",
        "icon": "📚",
        "sd_pack": {
            "filename": "english_trainer_sd_pack.zip",
            "label": "下載 SD 卡離線語音包 (483 組真人發音 WAV)",
            "hint": "解壓縮後將 english_trainer 資料夾放到 microSD 卡根目錄即可離線發音",
        },
        "targets": [
            {
                "device": "tab5",
                "device_name": "M5Stack Tab5",
                "chip_family": "ESP32-P4",
                "project_dir": "projects/tab5-english-trainer",
                "env": "tab5",
                "sd_filename": "EnglishTrainer_Tab5.bin",
            },
        ],
    },
    {
        "id": "ble_media",
        "name": "CoreS3 BLE 藍牙多媒體遙控器",
        "description": "M5Stack CoreS3 搭配 FACES Gamepad3 的 BLE HID 多媒體遙控器（LVGL 觸控介面，支援播放/暫停、上下曲、音量控制、靜音與閒置自動熄屏省電）。",
        "icon": "🎮",
        "targets": [
            {
                "device": "cores3",
                "device_name": "M5Stack CoreS3",
                "chip_family": "ESP32-S3",
                "project_dir": "projects/cores3-ble-media",
                "env": "m5stack-cores3",
                "sd_filename": "BleMediaRemote_CoreS3.bin",
            },
        ],
    },
]


def find_pio() -> str:
    candidates = [
        Path.home() / ".platformio" / "penv" / "bin" / "pio",
        Path.home() / ".platformio" / "penv" / "Scripts" / "pio.exe",
    ]
    for candidate in candidates:
        if candidate.exists():
            return str(candidate)
    which_pio = shutil.which("pio")
    if which_pio:
        return which_pio
    raise FileNotFoundError("PlatformIO CLI (pio) not found.")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def get_git_short_rev() -> str:
    try:
        out = subprocess.check_output(
            ["git", "rev-parse", "--short", "HEAD"],
            cwd=REPO_ROOT,
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        return out or "dev"
    except Exception:
        return "dev"


def build_and_export(selected_apps: set[str] | None, skip_build: bool) -> None:
    pio = find_pio()
    DOCS_FIRMWARE_DIR.mkdir(parents=True, exist_ok=True)
    now_iso = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC")
    version_tag = datetime.datetime.now(datetime.timezone.utc).strftime("%Y.%m.%d") + f"-{get_git_short_rev()}"

    catalog_path = DOCS_FIRMWARE_DIR / "catalog.json"
    existing_catalog = {}
    if catalog_path.exists():
        try:
            for item in json.loads(catalog_path.read_text(encoding="utf-8")).get("apps", []):
                existing_catalog[item["id"]] = item
        except Exception:
            pass

    catalog_apps = []

    for app in APPS:
        app_id = app["id"]
        if selected_apps and app_id not in selected_apps:
            if app_id in existing_catalog:
                catalog_apps.append(existing_catalog[app_id])
            continue

        app_out_dir = DOCS_FIRMWARE_DIR / app_id
        app_out_dir.mkdir(parents=True, exist_ok=True)

        exported_targets = []
        for target in app["targets"]:
            proj_dir = REPO_ROOT / target["project_dir"]
            env_name = target["env"]
            device = target["device"]

            if not skip_build:
                print(f"\n=== Building {app_id} / {device} ({proj_dir}) ===")
                subprocess.check_call([pio, "run", "-e", env_name], cwd=proj_dir)

            pio_build = proj_dir / ".pio" / "build" / env_name
            src_app_bin = pio_build / "firmware.bin"
            src_merged_bin = pio_build / "merged.bin"

            if not src_app_bin.exists():
                raise FileNotFoundError(f"Missing {src_app_bin}; run build first.")
            if not src_merged_bin.exists():
                raise FileNotFoundError(
                    f"Missing {src_merged_bin}; ensure platformio.ini runs post:../../../scripts/merge_firmware.py."
                )

            sd_filename = target["sd_filename"]
            merged_filename = f"{app_id}_{device}_merged.bin"
            manifest_filename = f"manifest_{app_id}_{device}.json"

            dst_app_bin = app_out_dir / sd_filename
            dst_merged_bin = app_out_dir / merged_filename
            dst_manifest = app_out_dir / manifest_filename

            shutil.copy2(src_app_bin, dst_app_bin)
            shutil.copy2(src_merged_bin, dst_merged_bin)

            manifest_data = {
                "name": f"{app['name']} - {target['device_name']}",
                "version": version_tag,
                "new_install_prompt_erase": True,
                "new_install_improv_wait_time": 0,
                "builds": [
                    {
                        "chipFamily": target["chip_family"],
                        "parts": [
                            {
                                "path": merged_filename,
                                "offset": 0,
                            }
                        ],
                    }
                ],
            }
            dst_manifest.write_text(
                json.dumps(manifest_data, ensure_ascii=False, indent=2) + "\n",
                encoding="utf-8",
            )

            exported_targets.append(
                {
                    "device": device,
                    "device_name": target["device_name"],
                    "chip_family": target["chip_family"],
                    "version": version_tag,
                    "built_at": now_iso,
                    "sd_bin": f"firmware/{app_id}/{sd_filename}",
                    "sd_filename": sd_filename,
                    "sd_size": dst_app_bin.stat().st_size,
                    "sd_sha256": sha256_file(dst_app_bin),
                    "merged_bin": f"firmware/{app_id}/{merged_filename}",
                    "merged_filename": merged_filename,
                    "merged_size": dst_merged_bin.stat().st_size,
                    "merged_sha256": sha256_file(dst_merged_bin),
                    "manifest": f"firmware/{app_id}/{manifest_filename}",
                }
            )
            print(f"[export] {app_id}/{device}: SD={sd_filename} ({dst_app_bin.stat().st_size:,} B), Merged={merged_filename} ({dst_merged_bin.stat().st_size:,} B)")

        app_entry = {
            "id": app_id,
            "name": app["name"],
            "description": app["description"],
            "icon": app["icon"],
            "targets": exported_targets,
        }
        if "sd_pack" in app:
            pack_cfg = app["sd_pack"]
            pack_path = app_out_dir / pack_cfg["filename"]
            if pack_path.exists():
                app_entry["sd_pack"] = {
                    "path": f"firmware/{app_id}/{pack_cfg['filename']}",
                    "filename": pack_cfg["filename"],
                    "label": pack_cfg["label"],
                    "hint": pack_cfg["hint"],
                    "size": pack_path.stat().st_size,
                    "sha256": sha256_file(pack_path),
                }
        # Preserve extra fields (e.g. android_apk, legacy_apk) from existing catalog
        if app_id in existing_catalog:
            for extra_key in ("android_apk", "legacy_apk"):
                if extra_key in existing_catalog[app_id] and extra_key not in app_entry:
                    app_entry[extra_key] = existing_catalog[app_id][extra_key]
        existing_catalog[app_id] = app_entry
        catalog_apps.append(app_entry)

    # Preserve existing catalog apps that are not managed by ESP APPS (e.g. math_grade5 APK-only app)
    managed_ids = {a["id"] for a in APPS}
    final_apps = []
    if catalog_path.exists():
        try:
            old_order = [item["id"] for item in json.loads(catalog_path.read_text(encoding="utf-8")).get("apps", [])]
        except Exception:
            old_order = []
    else:
        old_order = []

    seen_ids = set()
    for app_id in old_order:
        if app_id in existing_catalog:
            final_apps.append(existing_catalog[app_id])
            seen_ids.add(app_id)
    for app_entry in catalog_apps:
        if app_entry["id"] not in seen_ids:
            final_apps.append(app_entry)
            seen_ids.add(app_entry["id"])

    catalog_data = {
        "updated_at": now_iso,
        "version": version_tag,
        "apps": final_apps,
    }
    catalog_path.write_text(
        json.dumps(catalog_data, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )
    print(f"\nUpdated {catalog_path}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Build and export M5KidsProjects firmwares.")
    parser.add_argument(
        "--app",
        action="append",
        help="App id to build (repeatable). Defaults to all apps.",
    )
    parser.add_argument(
        "--skip-build",
        action="store_true",
        help="Skip pio run and only re-export already built binaries.",
    )
    args = parser.parse_args()
    selected = set(args.app) if args.app else None
    build_and_export(selected, skip_build=args.skip_build)
    return 0


if __name__ == "__main__":
    sys.exit(main())
