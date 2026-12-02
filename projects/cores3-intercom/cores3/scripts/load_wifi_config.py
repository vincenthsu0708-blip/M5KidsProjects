import configparser
import json
from pathlib import Path


Import("env")

project_dir = Path(env.subst("$PROJECT_DIR"))
config_path = project_dir / "wifi.ini"
config = configparser.ConfigParser(interpolation=None)

ssid = ""
password = ""
device_id = "cores3"
peer_id = "tab5"
peer_ip = ""
softap_ssid = "CoreS3-Intercom"
softap_password = "intercom1234"

if config_path.exists():
    config.read(config_path, encoding="utf-8")
    if not config.has_section("wifi"):
        raise RuntimeError("wifi.ini is missing the [wifi] section.")
    ssid = config.get("wifi", "ssid", fallback="").strip()
    password = config.get("wifi", "password", fallback="").strip()
    if config.has_section("intercom"):
        device_id = config.get("intercom", "device_id", fallback=device_id).strip() or device_id
        peer_id = config.get("intercom", "peer_id", fallback=peer_id).strip() or peer_id
        peer_ip = config.get("intercom", "peer_ip", fallback=peer_ip).strip()
        softap_ssid = config.get("intercom", "softap_ssid", fallback=softap_ssid).strip() or softap_ssid
        softap_password = config.get("intercom", "softap_password", fallback=softap_password).strip() or softap_password
else:
    print("wifi.ini not found; Wi-Fi STA credentials will remain empty.")

generated_dir = Path(env.subst("$BUILD_DIR")) / "generated"
generated_dir.mkdir(parents=True, exist_ok=True)
header_path = generated_dir / "wifi_credentials.h"
header_path.write_text(
    "#pragma once\n"
    f"#define WIFI_SSID {json.dumps(ssid)}\n"
    f"#define WIFI_PASSWORD {json.dumps(password)}\n"
    f"#define INTERCOM_DEVICE_ID {json.dumps(device_id)}\n"
    f"#define INTERCOM_PEER_ID {json.dumps(peer_id)}\n"
    f"#define INTERCOM_PEER_IP {json.dumps(peer_ip)}\n"
    f"#define INTERCOM_SOFTAP_SSID {json.dumps(softap_ssid)}\n"
    f"#define INTERCOM_SOFTAP_PASSWORD {json.dumps(softap_password)}\n",
    encoding="ascii",
)
env.Append(CPPPATH=[str(generated_dir)])

if ssid and password:
    print("Wi-Fi STA credentials loaded from wifi.ini.")
else:
    print("Wi-Fi STA credentials are empty; SoftAP fallback will be used.")
