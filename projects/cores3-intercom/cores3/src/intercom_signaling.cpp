#include "intercom_signaling.h"

#include <ArduinoJson.h>
#include <cstdlib>
#include <cstring>
#include <esp_wifi.h>
#include "intercom_config.h"

namespace intercom {

namespace {

esp_err_t setCoreS3Protocol(wifi_interface_t ifx, bool enableLongRange)
{
  constexpr uint8_t kStdProto = WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N;
  if (!enableLongRange) {
    return esp_wifi_set_protocol(ifx, kStdProto);
  }
  const esp_err_t lrErr = esp_wifi_set_protocol(ifx, kStdProto | WIFI_PROTOCOL_LR);
  if (lrErr != ESP_OK) {
    esp_wifi_set_protocol(ifx, kStdProto);
  }
  return lrErr;
}

uint8_t selectCleanSoftApChannel()
{
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  const int found = WiFi.scanNetworks(false, false, false, kSoftApScanMaxMsPerChan);

  static constexpr uint8_t kCandidates[3] = {11, 6, 1};
  int32_t scores[3] = {0, 0, 0};

  if (found > 0) {
    for (int i = 0; i < found; ++i) {
      const int32_t ch = WiFi.channel(i);
      if (ch < 1 || ch > 13) {
        continue;
      }
      const int32_t rssi = WiFi.RSSI(i);
      const int32_t strength = (rssi > -100) ? (rssi + 100) : 1;
      for (size_t k = 0; k < 3; ++k) {
        const int32_t dist = std::abs(ch - static_cast<int32_t>(kCandidates[k]));
        if (dist <= 3) {
          scores[k] += strength * (4 - dist);
        }
      }
    }
  }
  if (found >= 0) {
    WiFi.scanDelete();
  }

  uint8_t bestCh = kSoftApDefaultChannel;
  if (found > 0) {
    size_t bestIdx = 0;
    for (size_t k = 1; k < 3; ++k) {
      if (scores[k] < scores[bestIdx]) {
        bestIdx = k;
      }
    }
    bestCh = kCandidates[bestIdx];
  }

  Serial.printf("[RF] Scan found=%d scores(ch11=%ld,ch6=%ld,ch1=%ld) -> ch=%u\n",
      found,
      static_cast<long>(scores[0]),
      static_cast<long>(scores[1]),
      static_cast<long>(scores[2]),
      static_cast<unsigned>(bestCh));
  return bestCh;
}

void applyCoreS3RfTuning(wifi_interface_t ifx, bool enableLongRange, uint8_t apChannel)
{
  WiFi.setSleep(false);
  const esp_err_t psErr = esp_wifi_set_ps(WIFI_PS_NONE);
  const esp_err_t bwErr = esp_wifi_set_bandwidth(ifx, WIFI_BW_HT20);
  const esp_err_t protoErr = setCoreS3Protocol(ifx, enableLongRange);

  int8_t txBefore = 0;
  const esp_err_t txGetBeforeErr = esp_wifi_get_max_tx_power(&txBefore);
  const esp_err_t txSetErr = esp_wifi_set_max_tx_power(kWifiMaxTxPowerQuarterDbm);
  int8_t txAfter = 0;
  const esp_err_t txGetAfterErr = esp_wifi_get_max_tx_power(&txAfter);

  wifi_bandwidth_t activeBw = WIFI_BW_HT20;
  esp_wifi_get_bandwidth(ifx, &activeBw);
  uint8_t activeProto = 0;
  esp_wifi_get_protocol(ifx, &activeProto);
  wifi_ps_type_t activePs = WIFI_PS_NONE;
  esp_wifi_get_ps(&activePs);

  Serial.printf(
      "[RF] %s ch=%u bw=%d(err=%d) proto=0x%02X(req_err=%d) tx=%.2f->%.2fdBm(err=%d) ps=%d(err=%d)\n",
      (ifx == WIFI_IF_AP) ? "AP" : "STA",
      static_cast<unsigned>(apChannel),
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
    const char* staSsid,
    const char* staPass,
    const char* apSsid,
    const char* apPass,
    const char* deviceId,
    const char* peerId,
    const char* peerIp)
{
  staSsid_ = staSsid ? staSsid : "";
  staPass_ = staPass ? staPass : "";
  apSsid_ = (apSsid && std::strlen(apSsid) > 0) ? apSsid : kSoftApSsid;
  apPass_ = apPass ? apPass : "";
  deviceId_ = (deviceId && std::strlen(deviceId) > 0) ? deviceId : "cores3";
  defaultPeerId_ = (peerId && std::strlen(peerId) > 0) ? peerId : "tab5";
  peerIp_ = peerIp ? peerIp : "";
  remotePeerId_ = defaultPeerId_;

  if (hasStaCredentials()) {
    startStaMode();
  } else {
    startSoftApMode("熱點開好囉！");
  }

  server_.begin();
  server_.setNoDelay(true);
  serverStarted_ = true;
  return true;
}

void IntercomSignaling::startStaMode()
{
  closePeer(true, nullptr);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  applyCoreS3RfTuning(WIFI_IF_STA, false, 0);
  WiFi.begin(staSsid_.c_str(), staPass_.c_str());
  esp_wifi_set_max_tx_power(kWifiMaxTxPowerQuarterDbm);
  netMode_ = NetMode::StaConnecting;
  staConnectStartMs_ = millis();
  lastEvent_ = "正在找家裡網路...";
  Serial.printf("[NET] Starting STA: %s\n", staSsid_.c_str());
}

void IntercomSignaling::startSoftApMode(const char* reasonEvent)
{
  closePeer(true, nullptr);
  const uint8_t apChannel = selectCleanSoftApChannel();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);
  setCoreS3Protocol(WIFI_IF_AP, true);
  esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
  const char* passArg = (apPass_.length() >= 8) ? apPass_.c_str() : nullptr;
  WiFi.softAP(apSsid_.c_str(), passArg, apChannel, false, kSoftApMaxConnections);
  applyCoreS3RfTuning(WIFI_IF_AP, true, apChannel);
  netMode_ = NetMode::SoftAp;
  lastEvent_ = reasonEvent ? reasonEvent : "熱點開好囉！";
  Serial.printf("[NET] SoftAP started: SSID=%s IP=%s ch=%u\n",
      apSsid_.c_str(), WiFi.softAPIP().toString().c_str(), static_cast<unsigned>(apChannel));
}

void IntercomSignaling::toggleNetMode()
{
  if (netMode_ == NetMode::SoftAp) {
    if (!hasStaCredentials()) {
      lastEvent_ = "尚未設定家裡網路";
      return;
    }
    startStaMode();
  } else {
    startSoftApMode("已切到直連模式");
  }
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
      lastEvent_ = "接通囉！開始聊天";
      changed = true;
    }
    return true;
  }

  if (std::strcmp(type, "reject") == 0) {
    if (callState_ != CallState::Idle
        && (activeCallId_.isEmpty() || msgCallId.isEmpty() || msgCallId == activeCallId_)) {
      resetCallToIdle("好朋友現在在忙喔");
      changed = true;
    }
    return true;
  }

  if (std::strcmp(type, "hangup") == 0) {
    if (callState_ != CallState::Idle
        && (activeCallId_.isEmpty() || msgCallId.isEmpty() || msgCallId == activeCallId_)) {
      resetCallToIdle("好朋友說掰掰囉");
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

bool IntercomSignaling::update(uint32_t nowMs)
{
  bool changed = false;

  if (netMode_ == NetMode::StaConnecting) {
    if (WiFi.status() == WL_CONNECTED) {
      esp_wifi_set_max_tx_power(kWifiMaxTxPowerQuarterDbm);
      netMode_ = NetMode::StaConnected;
      lastEvent_ = "連上家裡網路囉！";
      Serial.printf("[NET] STA connected: %s ch=%ld rssi=%ddBm\n",
          WiFi.localIP().toString().c_str(),
          static_cast<long>(WiFi.channel()),
          WiFi.RSSI());
      changed = true;
    } else if (nowMs - staConnectStartMs_ >= kStaConnectTimeoutMs) {
      startSoftApMode("改用直連模式囉");
      changed = true;
    }
  } else if (netMode_ == NetMode::StaConnected && WiFi.status() != WL_CONNECTED) {
    startSoftApMode("改用直連模式囉");
    changed = true;
  }

  if (serverStarted_) {
    WiFiClient incoming = server_.accept();
    if (incoming) {
      if (peer_.connected()) {
        incoming.stop();
      } else {
        peer_ = incoming;
        peer_.setNoDelay(true);
        rxLen_ = 0;
        rxOverflow_ = false;
        wasPeerConnected_ = true;
        lastPeerRxMs_ = nowMs;
        lastHeartbeatTxMs_ = nowMs;
        if (callState_ == CallState::Calling) {
          sendControlMessage("call", activeCallId_, remotePeerId_);
          lastEvent_ = "已呼叫好朋友！";
          Serial.println("[SIG] Peer connected while calling -> sent call");
        } else {
          lastEvent_ = "找到好朋友囉！";
        }
        Serial.printf("[SIG] Peer connected: %s\n", peer_.remoteIP().toString().c_str());
        changed = true;
      }
    }
  }

  const bool nowPeerConnected = peer_.connected();
  if (wasPeerConnected_ && !nowPeerConnected) {
    const bool hadCall = (callState_ != CallState::Idle);
    closePeer(hadCall, hadCall ? "好朋友斷線囉" : "好朋友先離開囉");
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

  if (!peer_.connected() && peerIp_.length() > 0) {
    if (peer_.connect(peerIp_.c_str(), kControlPort, 1000)) {
      peer_.setNoDelay(true);
      wasPeerConnected_ = true;
      lastPeerRxMs_ = nowMs;
      lastHeartbeatTxMs_ = nowMs;
    }
  }

  callState_ = CallState::Calling;
  stateEnteredMs_ = nowMs;

  if (peer_.connected()) {
    sendControlMessage("call", activeCallId_, remotePeerId_);
    lastEvent_ = "等好朋友接起來...";
  } else {
    lastEvent_ = "等待好朋友連進來...";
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
    resetCallToIdle("接聽失敗囉");
    return false;
  }
  callState_ = CallState::Connected;
  stateEnteredMs_ = millis();
  lastEvent_ = "接通囉！開始聊天";
  return true;
}

bool IntercomSignaling::rejectCall()
{
  if (callState_ != CallState::Ringing) {
    return false;
  }
  sendControlMessage("reject", activeCallId_, remotePeerId_);
  resetCallToIdle("先不接這通囉");
  return true;
}

bool IntercomSignaling::hangup()
{
  if (callState_ != CallState::Calling && callState_ != CallState::Connected) {
    return false;
  }
  sendControlMessage("hangup", activeCallId_, remotePeerId_);
  resetCallToIdle("掛掉電話囉！");
  return true;
}

String IntercomSignaling::ipAddress() const
{
  if (netMode_ == NetMode::SoftAp) {
    return WiFi.softAPIP().toString();
  }
  if (netMode_ == NetMode::StaConnected) {
    return WiFi.localIP().toString();
  }
  return "連線中...";
}

String IntercomSignaling::peerLabel()
{
  if (peer_.connected()) {
    return "已連上";
  }
  if (peerIp_.length() > 0) {
    return "已設位址";
  }
  return "找朋友中";
}

IPAddress IntercomSignaling::peerIpAddress()
{
  return peer_.connected() ? peer_.remoteIP() : IPAddress(0, 0, 0, 0);
}

const char* IntercomSignaling::callStateText() const
{
  switch (callState_) {
    case CallState::Idle:
      return "準備好囉！";
    case CallState::Calling:
      return "正在呼叫...";
    case CallState::Ringing:
      return "叮咚！來電囉";
    case CallState::Connected:
      return "通話中！";
  }
  return "準備好囉！";
}

const char* IntercomSignaling::netModeText() const
{
  switch (netMode_) {
    case NetMode::SoftAp:
      return "直連";
    case NetMode::StaConnecting:
      return "連線中";
    case NetMode::StaConnected:
      return "區網";
  }
  return "直連";
}

} // namespace intercom
