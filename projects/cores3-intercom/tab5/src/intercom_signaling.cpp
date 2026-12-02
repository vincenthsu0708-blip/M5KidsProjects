#include "intercom_signaling.h"

#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <esp_wifi.h>
#include "intercom_config.h"

namespace intercom {

namespace {

void applyTab5StaRfTuning(bool enableLongRange)
{
  WiFi.setSleep(false);
  const esp_err_t psErr = esp_wifi_set_ps(WIFI_PS_NONE);
  const esp_err_t bwErr = esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);

  constexpr uint8_t kStdProto = WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N;
#ifdef WIFI_PROTOCOL_11AX
  constexpr uint8_t kHomeProto = kStdProto | WIFI_PROTOCOL_11AX;
#else
  constexpr uint8_t kHomeProto = kStdProto;
#endif
  esp_err_t protoErr = ESP_OK;
  if (enableLongRange) {
    protoErr = esp_wifi_set_protocol(WIFI_IF_STA, kStdProto | WIFI_PROTOCOL_LR);
    if (protoErr != ESP_OK) {
      // Safe fallback if ESP-Hosted C6 slave rejects LR bit over RPC.
      esp_wifi_set_protocol(WIFI_IF_STA, kStdProto);
    }
  } else {
    protoErr = esp_wifi_set_protocol(WIFI_IF_STA, kHomeProto);
  }

  int8_t txBefore = 0;
  const esp_err_t txGetBeforeErr = esp_wifi_get_max_tx_power(&txBefore);
  const esp_err_t txSetErr = esp_wifi_set_max_tx_power(kWifiMaxTxPowerQuarterDbm);
  int8_t txAfter = 0;
  const esp_err_t txGetAfterErr = esp_wifi_get_max_tx_power(&txAfter);

  wifi_bandwidth_t activeBw = WIFI_BW_HT20;
  esp_wifi_get_bandwidth(WIFI_IF_STA, &activeBw);
  uint8_t activeProto = 0;
  esp_wifi_get_protocol(WIFI_IF_STA, &activeProto);
  wifi_ps_type_t activePs = WIFI_PS_NONE;
  esp_wifi_get_ps(&activePs);

  Serial.printf(
      "[RF] STA(%s) bw=%d(err=%d) proto=0x%02X(req_err=%d) tx=%.2f->%.2fdBm(err=%d) ps=%d(err=%d)\n",
      enableLongRange ? "DirectAp" : "HomeLan",
      static_cast<int>(activeBw),
      static_cast<int>(bwErr),
      static_cast<unsigned>(activeProto),
      static_cast<int>(protoErr),
      (txGetBeforeErr == ESP_OK) ? (static_cast<float>(txBefore) * 0.25f) : -1.0f,
      (txGetAfterErr == ESP_OK) ? (static_cast<float>(txAfter) * 0.25f) : -1.0f,
      static_cast<int>(txSetErr),
      static_cast<int>(activePs),
      static_cast<int>(psErr));
}

} // namespace

IntercomSignaling::IntercomSignaling() : server_(kControlPort) {}

bool IntercomSignaling::begin(
    const char* lanSsid,
    const char* lanPass,
    const char* lanPeerIp,
    const char* directSsid,
    const char* directPass,
    const char* directPeerIp,
    const char* deviceId,
    const char* peerId,
    bool defaultToLan)
{
  lanSsid_ = lanSsid ? lanSsid : "";
  lanPass_ = lanPass ? lanPass : "";
  lanPeerIp_ = lanPeerIp ? lanPeerIp : "";
  directSsid_ = (directSsid && std::strlen(directSsid) > 0) ? directSsid : "CoreS3-Intercom";
  directPass_ = directPass ? directPass : "";
  directPeerIp_ = (directPeerIp && std::strlen(directPeerIp) > 0) ? directPeerIp : "192.168.4.1";
  deviceId_ = (deviceId && std::strlen(deviceId) > 0) ? deviceId : "tab5";
  defaultPeerId_ = (peerId && std::strlen(peerId) > 0) ? peerId : "cores3";
  remotePeerId_ = defaultPeerId_;

  // Tab5 ESP32-C6 hosted Wi-Fi SDIO pins must be configured once before WiFi.mode().
  WiFi.setPins(
      kWifiSdioClk,
      kWifiSdioCmd,
      kWifiSdioD0,
      kWifiSdioD1,
      kWifiSdioD2,
      kWifiSdioD3,
      kWifiSdioRst);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);

  const NetProfile initialProfile =
      (defaultToLan && hasLanCredentials()) ? NetProfile::HomeLan : NetProfile::DirectAp;
  applyProfile(
      initialProfile,
      initialProfile == NetProfile::HomeLan ? "正在連家裡網路..." : "正在找小熊熱點...");
  return true;
}

void IntercomSignaling::applyProfile(NetProfile profile, const char* reasonEvent)
{
  closePeer(true, nullptr);
  if (serverStarted_) {
    server_.end();
    serverStarted_ = false;
  }

  netProfile_ = profile;
  netStatus_ = NetStatus::Connecting;
  WiFi.disconnect(false);
  applyTab5StaRfTuning(netProfile_ == NetProfile::DirectAp);

  const String ssid = activeSsid();
  const String& pass = (netProfile_ == NetProfile::DirectAp) ? directPass_ : lanPass_;
  if (ssid.length() > 0) {
    WiFi.begin(ssid.c_str(), pass.length() > 0 ? pass.c_str() : nullptr);
  }
  lastWifiBeginMs_ = millis();
  lastDialMs_ = 0;

  lastEvent_ = reasonEvent ? reasonEvent : (String("連線中：") + ssid);
  pushLog(netProfile_ == NetProfile::DirectAp ? "啟動直連模式" : "啟動家裡網路");
  Serial.printf("[NET] Connecting %s SSID=%s target=%s\n",
      profileText(), ssid.c_str(), activeTargetIp().c_str());
}

bool IntercomSignaling::toggleProfile()
{
  if (netProfile_ == NetProfile::DirectAp) {
    if (!hasLanCredentials()) {
      lastEvent_ = "還沒在 wifi.ini 設定家裡網路喔";
      pushLog("還沒設定家裡網路");
      return false;
    }
    applyProfile(NetProfile::HomeLan, "切換成家裡網路囉！");
  } else {
    applyProfile(NetProfile::DirectAp, "切換成直連模式囉！");
  }
  return true;
}

void IntercomSignaling::forceReconnect()
{
  applyProfile(netProfile_, "正在重新找訊號...");
}

void IntercomSignaling::closePeer(bool resetCall, const char* reasonEvent)
{
  if (peer_) {
    peer_.stop();
  }
  wasPeerConnected_ = false;
  rxLen_ = 0;
  rxOverflow_ = false;
  if (resetCall) {
    resetCallToIdle(reasonEvent);
  } else if (reasonEvent != nullptr) {
    lastEvent_ = reasonEvent;
  }
}

void IntercomSignaling::resetCallToIdle(const char* eventText)
{
  callState_ = CallState::Idle;
  activeCallId_ = "";
  remotePeerId_ = defaultPeerId_;
  peerCamOn_ = true;
  peerWeakPause_ = false;
  peerVideoStateChanged_ = false;
  if (eventText != nullptr) {
    lastEvent_ = eventText;
  }
}

bool IntercomSignaling::sendVideoState(bool camOn, bool weakPause)
{
  if (!peer_.connected() || callState_ != CallState::Connected) {
    return false;
  }

  JsonDocument doc;
  doc["type"] = "video_state";
  doc["call_id"] = activeCallId_;
  doc["from"] = deviceId_;
  doc["to"] = remotePeerId_.length() > 0 ? remotePeerId_ : defaultPeerId_;
  doc["timestamp"] = millis();
  doc["cam_on"] = camOn;
  doc["weak_pause"] = weakPause;

  char outBuf[256];
  const size_t len = serializeJson(doc, outBuf, sizeof(outBuf) - 2);
  if (len == 0 || len >= sizeof(outBuf) - 2) {
    return false;
  }
  outBuf[len] = '\n';
  outBuf[len + 1] = '\0';

  const size_t written = peer_.write(reinterpret_cast<const uint8_t*>(outBuf), len + 1);
  if (written != len + 1) {
    return false;
  }
  Serial.printf("[SIG TX] video_state cam=%d weak=%d\n", camOn ? 1 : 0, weakPause ? 1 : 0);
  return true;
}

bool IntercomSignaling::takePeerVideoStateChanged()
{
  const bool wasChanged = peerVideoStateChanged_;
  peerVideoStateChanged_ = false;
  return wasChanged;
}

void IntercomSignaling::pushLog(const String& entry)
{
  const uint32_t sec = millis() / 1000;
  char formatted[kLogLineLen];
  std::snprintf(formatted, sizeof(formatted), "[%lu秒] %s",
      static_cast<unsigned long>(sec), entry.c_str());

  const size_t writeIdx = (logHead_ + logCount_) % kLogCapacity;
  std::strncpy(logs_[writeIdx], formatted, kLogLineLen - 1);
  logs_[writeIdx][kLogLineLen - 1] = '\0';

  if (logCount_ < kLogCapacity) {
    ++logCount_;
  } else {
    logHead_ = (logHead_ + 1) % kLogCapacity;
  }
}

const char* IntercomSignaling::logEntry(size_t indexFromOldest) const
{
  if (indexFromOldest >= logCount_) {
    return "";
  }
  const size_t idx = (logHead_ + indexFromOldest) % kLogCapacity;
  return logs_[idx];
}

void IntercomSignaling::onPeerLinkEstablished(uint32_t nowMs, const char* sourceTag)
{
  peer_.setNoDelay(true);
  rxLen_ = 0;
  rxOverflow_ = false;
  wasPeerConnected_ = true;
  lastPeerRxMs_ = nowMs;
  lastHeartbeatTxMs_ = nowMs;

  sendControlMessage("heartbeat", activeCallId_, remotePeerId_);

  if (callState_ == CallState::Calling) {
    sendControlMessage("call", activeCallId_, remotePeerId_);
    lastEvent_ = "找到好朋友，送出呼叫囉！";
    pushLog("找到朋友，送出呼叫！");
  } else {
    lastEvent_ = "找到好朋友囉！可以打電話";
    pushLog("找到好朋友囉！");
  }
  Serial.printf("[SIG] %s connected: %s\n", sourceTag, peer_.remoteIP().toString().c_str());
}

void IntercomSignaling::acceptIncomingPeer(uint32_t nowMs)
{
  if (!serverStarted_) {
    return;
  }
  WiFiClient incoming = server_.accept();
  if (!incoming) {
    return;
  }
  if (peer_.connected()) {
    incoming.stop();
    return;
  }
  peer_ = incoming;
  onPeerLinkEstablished(nowMs, "Peer RX");
}

bool IntercomSignaling::dialPeerIfNeeded(uint32_t nowMs, bool logAttempt)
{
  const String targetIp = activeTargetIp();
  if (netStatus_ != NetStatus::Connected || peer_.connected() || targetIp.isEmpty()) {
    return false;
  }

  lastDialMs_ = nowMs;
  if (logAttempt) {
    Serial.printf("[SIG] Dialing %s:%u\n", targetIp.c_str(), kControlPort);
  }
  if (peer_.connect(targetIp.c_str(), kControlPort, kPeerConnectTimeoutMs)) {
    onPeerLinkEstablished(nowMs, "Peer TX");
    return true;
  }
  return false;
}

bool IntercomSignaling::sendControlMessage(
    const char* type,
    const String& callId,
    const String& targetId)
{
  if (!peer_.connected()) {
    return false;
  }

  JsonDocument doc;
  doc["type"] = type;
  doc["call_id"] = callId;
  doc["from"] = deviceId_;
  doc["to"] = targetId.length() > 0 ? targetId : defaultPeerId_;
  doc["timestamp"] = millis();

  char outBuf[256];
  const size_t len = serializeJson(doc, outBuf, sizeof(outBuf) - 2);
  if (len == 0 || len >= sizeof(outBuf) - 2) {
    return false;
  }
  outBuf[len] = '\n';
  outBuf[len + 1] = '\0';

  const size_t written = peer_.write(reinterpret_cast<const uint8_t*>(outBuf), len + 1);
  if (written != len + 1) {
    return false;
  }

  if (std::strcmp(type, "heartbeat") != 0) {
    if (std::strcmp(type, "call") == 0) {
      pushLog("我：撥電話給朋友");
    } else if (std::strcmp(type, "accept") == 0) {
      pushLog("我：接聽電話囉！");
    } else if (std::strcmp(type, "reject") == 0) {
      pushLog("我：先不接喔");
    } else if (std::strcmp(type, "hangup") == 0) {
      pushLog("我：掛電話說掰掰");
    }
    Serial.printf("[SIG TX] %s", outBuf);
  }
  return true;
}

bool IntercomSignaling::processRxLine(const char* line, uint32_t nowMs, bool& changed)
{
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, line);
  if (err) {
    Serial.printf("[SIG] JSON error: %s\n", err.c_str());
    return false;
  }

  const char* type = doc["type"] | "";
  if (std::strlen(type) == 0) {
    return false;
  }

  const String msgCallId = doc["call_id"] | "";
  const String msgFrom = doc["from"] | defaultPeerId_.c_str();
  lastPeerRxMs_ = nowMs;

  if (std::strcmp(type, "heartbeat") == 0) {
    return true;
  }

  Serial.printf("[SIG RX] type=%s from=%s call_id=%s\n",
      type, msgFrom.c_str(), msgCallId.c_str());

  if (std::strcmp(type, "call") == 0) {
    if (callState_ == CallState::Idle) {
      activeCallId_ = msgCallId.length() > 0 ? msgCallId : (msgFrom + "-" + String(nowMs));
      remotePeerId_ = msgFrom;
      callState_ = CallState::Ringing;
      stateEnteredMs_ = nowMs;
      lastEvent_ = "好朋友打電話來囉！";
      pushLog("朋友：打電話來囉！");
      changed = true;
    } else {
      sendControlMessage("reject", msgCallId, msgFrom);
    }
    return true;
  }

  if (std::strcmp(type, "accept") == 0) {
    if (callState_ == CallState::Calling
        && (activeCallId_.isEmpty() || msgCallId.isEmpty() || msgCallId == activeCallId_)) {
      remotePeerId_ = msgFrom;
      callState_ = CallState::Connected;
      stateEnteredMs_ = nowMs;
      lastEvent_ = "接通囉！開始跟朋友聊聊天";
      pushLog("朋友：接起來囉！");
      changed = true;
    }
    return true;
  }

  if (std::strcmp(type, "reject") == 0) {
    if (callState_ != CallState::Idle
        && (activeCallId_.isEmpty() || msgCallId.isEmpty() || msgCallId == activeCallId_)) {
      resetCallToIdle("好朋友現在在忙喔");
      pushLog("朋友：在忙不接喔");
      changed = true;
    }
    return true;
  }

  if (std::strcmp(type, "hangup") == 0) {
    if (callState_ != CallState::Idle
        && (activeCallId_.isEmpty() || msgCallId.isEmpty() || msgCallId == activeCallId_)) {
      resetCallToIdle("好朋友說掰掰囉");
      pushLog("朋友：掛掉電話囉");
      changed = true;
    }
    return true;
  }

  if (std::strcmp(type, "video_state") == 0) {
    if (callState_ == CallState::Connected
        && (activeCallId_.isEmpty() || msgCallId.isEmpty() || msgCallId == activeCallId_)) {
      const bool nextCamOn = doc["cam_on"] | true;
      const bool nextWeakPause = doc["weak_pause"] | false;
      if (nextCamOn != peerCamOn_ || nextWeakPause != peerWeakPause_) {
        peerCamOn_ = nextCamOn;
        peerWeakPause_ = nextWeakPause;
        peerVideoStateChanged_ = true;
      }
      Serial.printf("[SIG RX] video_state cam=%d weak=%d\n",
          peerCamOn_ ? 1 : 0, peerWeakPause_ ? 1 : 0);
    }
    return true;
  }

  return false;
}

bool IntercomSignaling::update(uint32_t nowMs, bool allowActiveDial)
{
  bool changed = false;
  const bool wifiConnectedNow = (WiFi.status() == WL_CONNECTED);

  if (netStatus_ == NetStatus::Connecting) {
    if (wifiConnectedNow) {
      WiFi.setSleep(false);
      esp_wifi_set_ps(WIFI_PS_NONE);
      esp_wifi_set_max_tx_power(kWifiMaxTxPowerQuarterDbm);
      int8_t actualTx = 0;
      const esp_err_t txErr = esp_wifi_get_max_tx_power(&actualTx);
      netStatus_ = NetStatus::Connected;
      if (!serverStarted_) {
        server_.begin();
        server_.setNoDelay(true);
        serverStarted_ = true;
      }
      lastDialMs_ = 0; // Promptly dial peer on first connected tick.
      lastEvent_ = String("已連上網路 ") + WiFi.localIP().toString();
      pushLog(String("連上囉 ") + WiFi.localIP().toString());
      Serial.printf("[NET] WiFi connected: IP=%s ch=%ld rssi=%ddBm tx=%.2fdBm(err=%d)\n",
          WiFi.localIP().toString().c_str(),
          static_cast<long>(WiFi.channel()),
          WiFi.RSSI(),
          (txErr == ESP_OK) ? (static_cast<float>(actualTx) * 0.25f) : -1.0f,
          static_cast<int>(txErr));
      changed = true;
    } else if (nowMs - lastWifiBeginMs_ >= kWifiReconnectIntervalMs) {
      lastWifiBeginMs_ = nowMs;
      const String ssid = activeSsid();
      const String& pass = (netProfile_ == NetProfile::DirectAp) ? directPass_ : lanPass_;
      if (ssid.length() > 0) {
        WiFi.begin(ssid.c_str(), pass.length() > 0 ? pass.c_str() : nullptr);
      }
    }
  } else if (!wifiConnectedNow) {
    netStatus_ = NetStatus::Connecting;
    lastWifiBeginMs_ = nowMs;
    const bool hadCall = (callState_ != CallState::Idle);
    closePeer(hadCall, "Wi-Fi 斷線囉，重連中...");
    pushLog("網路斷開，重試中");
    changed = true;
  }

  if (netStatus_ == NetStatus::Connected) {
    acceptIncomingPeer(nowMs);

    if (!peer_.connected()
        && allowActiveDial
        && !activeTargetIp().isEmpty()
        && (lastDialMs_ == 0 || (nowMs - lastDialMs_ >= kPeerDialIntervalMs))) {
      if (dialPeerIfNeeded(nowMs, false)) {
        changed = true;
      }
    }
  }

  const bool nowPeerConnected = peer_.connected();
  if (wasPeerConnected_ && !nowPeerConnected) {
    const bool hadCall = (callState_ != CallState::Idle);
    closePeer(hadCall, hadCall ? "好朋友斷線囉" : "好朋友先離開囉");
    pushLog("好朋友離開連線囉");
    changed = true;
  } else if (nowPeerConnected) {
    while (peer_.available() > 0) {
      const int ch = peer_.read();
      if (ch < 0) {
        break;
      }
      if (ch == '\r') {
        continue;
      }
      if (ch == '\n') {
        if (!rxOverflow_ && rxLen_ > 0) {
          rxBuf_[rxLen_] = '\0';
          processRxLine(rxBuf_, nowMs, changed);
        }
        rxLen_ = 0;
        rxOverflow_ = false;
      } else if (!rxOverflow_) {
        if (rxLen_ < sizeof(rxBuf_) - 1) {
          rxBuf_[rxLen_++] = static_cast<char>(ch);
        } else {
          rxOverflow_ = true;
        }
      }
    }

    if (nowMs - lastHeartbeatTxMs_ >= kHeartbeatIntervalMs) {
      lastHeartbeatTxMs_ = nowMs;
      sendControlMessage("heartbeat", activeCallId_, remotePeerId_);
    }

    if (nowMs - lastPeerRxMs_ >= kPeerTimeoutMs) {
      closePeer(true, "好朋友暫時離開囉");
      pushLog("好朋友沒有回應喔");
      changed = true;
    }
  }

  if ((callState_ == CallState::Calling || callState_ == CallState::Ringing)
      && (nowMs - stateEnteredMs_ >= kRingTimeoutMs)) {
    if (peer_.connected()) {
      sendControlMessage(callState_ == CallState::Calling ? "hangup" : "reject",
          activeCallId_, remotePeerId_);
    }
    resetCallToIdle("沒有人接聽喔");
    pushLog("響太久沒人接喔");
    changed = true;
  }

  return changed;
}

bool IntercomSignaling::startCall()
{
  if (callState_ != CallState::Idle) {
    return false;
  }

  const uint32_t nowMs = millis();
  activeCallId_ = deviceId_ + "-" + String(nowMs);
  remotePeerId_ = defaultPeerId_;

  if (!peer_.connected()) {
    dialPeerIfNeeded(nowMs, true);
  }

  callState_ = CallState::Calling;
  stateEnteredMs_ = nowMs;

  if (peer_.connected()) {
    sendControlMessage("call", activeCallId_, remotePeerId_);
    lastEvent_ = "等好朋友接電話中...";
  } else {
    lastEvent_ = "正在等好朋友連進來...";
    pushLog("等朋友連上後呼叫");
    Serial.println("[SIG] Calling started (waiting for peer on TCP 8080)");
  }
  return true;
}

bool IntercomSignaling::acceptCall()
{
  if (callState_ != CallState::Ringing) {
    return false;
  }
  if (!sendControlMessage("accept", activeCallId_, remotePeerId_)) {
    resetCallToIdle("接聽失敗了喔");
    return false;
  }
  callState_ = CallState::Connected;
  stateEnteredMs_ = millis();
  lastEvent_ = "接通囉！開始跟朋友聊聊天";
  return true;
}

bool IntercomSignaling::rejectCall()
{
  if (callState_ != CallState::Ringing) {
    return false;
  }
  sendControlMessage("reject", activeCallId_, remotePeerId_);
  resetCallToIdle("先不接這通電話囉");
  return true;
}

bool IntercomSignaling::hangup()
{
  if (callState_ != CallState::Calling && callState_ != CallState::Connected) {
    return false;
  }
  sendControlMessage("hangup", activeCallId_, remotePeerId_);
  resetCallToIdle("電話掛掉囉！");
  return true;
}

String IntercomSignaling::activeSsid() const
{
  return (netProfile_ == NetProfile::DirectAp) ? directSsid_ : lanSsid_;
}

String IntercomSignaling::activeTargetIp() const
{
  return (netProfile_ == NetProfile::DirectAp) ? directPeerIp_ : lanPeerIp_;
}

String IntercomSignaling::ipAddress() const
{
  if (netStatus_ == NetStatus::Connected) {
    return WiFi.localIP().toString();
  }
  return "找訊號中...";
}

String IntercomSignaling::peerAddressText()
{
  if (peer_.connected()) {
    return "已連上好朋友！";
  }
  if (netStatus_ == NetStatus::Connected) {
    return activeTargetIp().length() > 0 ? "正在找好朋友..." : "等待好朋友連入";
  }
  return "尚未連上網路";
}

IPAddress IntercomSignaling::peerIpAddress()
{
  return peer_.connected() ? peer_.remoteIP() : IPAddress(0, 0, 0, 0);
}

const char* IntercomSignaling::profileText() const
{
  return (netProfile_ == NetProfile::DirectAp) ? "直連模式" : "家裡網路";
}

const char* IntercomSignaling::callStateText() const
{
  switch (callState_) {
    case CallState::Idle:
      return "準備好囉！";
    case CallState::Calling:
      return "正在呼叫中...";
    case CallState::Ringing:
      return "叮咚！有來電囉！";
    case CallState::Connected:
      return "接通囉！聊聊天";
  }
  return "準備好囉！";
}

} // namespace intercom
