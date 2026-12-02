"""PlatformIO post-build script to produce merged.bin (offset 0x0) alongside firmware.bin.

- firmware.bin: App-only binary suitable for M5Launcher (microSD card / Wi-Fi OTA).
- merged.bin:   Full flash image starting at 0x0 for Chrome Web Serial (ESP Web Tools / esptool-js).
"""

import os
import subprocess
from pathlib import Path

Import("env")


def _build_merged_bin(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    app_bin = Path(str(target[0]))
    merged_bin = build_dir / "merged.bin"

    board = env.BoardConfig()
    mcu = board.get("build.mcu", "esp32")
    flash_mode = env.subst("${__get_board_flash_mode(__env__)}") or board.get("build.flash_mode", "dio")
    flash_freq = env.subst("${__get_board_f_image(__env__)}") or "80m"
    flash_size = board.get("upload.flash_size", "16MB")
    app_offset = env.subst("$ESP32_APP_OFFSET") or "0x10000"

    python_exe = env.subst("$PYTHONEXE")
    uploader = env.subst("$UPLOADER")

    cmd = [
        python_exe,
        uploader,
        "--chip",
        mcu,
        "merge-bin",
        "-o",
        str(merged_bin),
        "--flash-mode",
        flash_mode,
        "--flash-freq",
        flash_freq,
        "--flash-size",
        flash_size,
    ]

    for offset, img_path in env.get("FLASH_EXTRA_IMAGES", []):
        resolved = env.subst(img_path)
        if os.path.exists(resolved):
            cmd.extend([str(offset), resolved])

    cmd.extend([str(app_offset), str(app_bin)])

    print(f"[merge_firmware] Merging full 0x0 image for {mcu} -> {merged_bin}")
    subprocess.check_call(cmd)
    print(
        f"[merge_firmware] Ready:\n"
        f"  - M5Launcher app bin : {app_bin} ({app_bin.stat().st_size:,} bytes)\n"
        f"  - Web Serial 0x0 bin : {merged_bin} ({merged_bin.stat().st_size:,} bytes)"
    )


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", _build_merged_bin)
