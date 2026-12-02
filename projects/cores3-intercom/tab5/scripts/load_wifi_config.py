import configparser
import json
from pathlib import Path


Import("env")

project_dir = Path(env.subst("$PROJECT_DIR"))
config_path = project_dir / "wifi.ini"
config = configparser.ConfigParser(interpolation=None)

lan_ssid = ""
lan_password = ""
device_id = "tab5"
peer_id = "cores3"
lan_peer_ip = ""
softap_ssid = "CoreS3-Intercom"
softap_password = "intercom1234"
softap_peer_ip = "192.168.4.1"
default_profile = "ap"

if config_path.exists():
    config.read(config_path, encoding="utf-8")
    if config.has_section("wifi"):
        lan_ssid = config.get("wifi", "ssid", fallback="").strip()
        lan_password = config.get("wifi", "password", fallback="").strip()
    if config.has_section("intercom"):
        default_profile = config.get("intercom", "default_profile", fallback=default_profile).strip().lower()
        device_id = config.get("intercom", "device_id", fallback=device_id).strip() or device_id
        peer_id = config.get("intercom", "peer_id", fallback=peer_id).strip() or peer_id
        lan_peer_ip = (
            config.get("intercom", "lan_peer_ip", fallback="").strip()
            or config.get("intercom", "peer_ip", fallback="").strip()
        )
        softap_ssid = config.get("intercom", "softap_ssid", fallback=softap_ssid).strip() or softap_ssid
        softap_password = config.get("intercom", "softap_password", fallback=softap_password).strip() or softap_password
        softap_peer_ip = config.get("intercom", "softap_peer_ip", fallback=softap_peer_ip).strip() or softap_peer_ip
else:
    print("wifi.ini not found; Tab5 will default to Direct SoftAP (CoreS3-Intercom).")

has_lan_creds = bool(lan_ssid and lan_password)
default_lan = 1 if (default_profile == "lan" and has_lan_creds) else 0

generated_dir = Path(env.subst("$BUILD_DIR")) / "generated"
generated_dir.mkdir(parents=True, exist_ok=True)
header_path = generated_dir / "wifi_credentials.h"
header_path.write_text(
    "#pragma once\n"
    f"#define WIFI_LAN_SSID {json.dumps(lan_ssid)}\n"
    f"#define WIFI_LAN_PASSWORD {json.dumps(lan_password)}\n"
    f"#define INTERCOM_DEVICE_ID {json.dumps(device_id)}\n"
    f"#define INTERCOM_PEER_ID {json.dumps(peer_id)}\n"
    f"#define INTERCOM_LAN_PEER_IP {json.dumps(lan_peer_ip)}\n"
    f"#define INTERCOM_DIRECT_SSID {json.dumps(softap_ssid)}\n"
    f"#define INTERCOM_DIRECT_PASSWORD {json.dumps(softap_password)}\n"
    f"#define INTERCOM_DIRECT_PEER_IP {json.dumps(softap_peer_ip)}\n"
    f"#define INTERCOM_DEFAULT_LAN {default_lan}\n",
    encoding="ascii",
)
env.Append(CPPPATH=[str(generated_dir)])

if has_lan_creds:
    mode_label = "Home LAN" if default_lan else "Direct SoftAP (Home LAN configured for toggle)"
    print(f"Home LAN Wi-Fi credentials loaded from wifi.ini; startup profile: {mode_label}.")
else:
    print("Home LAN Wi-Fi credentials are empty; startup profile: Direct SoftAP (CoreS3-Intercom).")
