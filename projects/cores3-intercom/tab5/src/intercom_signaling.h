#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <cstddef>
#include <cstdint>

namespace intercom {

/// Dual-profile Wi-Fi STA manager (Direct SoftAP / Home LAN) + protocol.md TCP 8080 NDJSON signaling.
class IntercomSignaling {
 public:
  static constexpr size_t kLogCapacity = 4;
  static constexpr size_t kLogLineLen = 96;

  enum class NetProfile {
    DirectAp,
    HomeLan
  };

  enum class NetStatus {
    Connecting,
    Connected
  };

  enum class CallState {
    Idle,
    Calling,
    Ringing,
    Connected
  };

  IntercomSignaling();

  bool begin(
      const char* lanSsid,
      const char* lanPass,
      const char* lanPeerIp,
      const char* directSsid,
      const char* directPass,
      const char* directPeerIp,
      const char* deviceId,
      const char* peerId,
      bool defaultToLan);

  bool update(uint32_t nowMs, bool allowActiveDial);
  bool toggleProfile();
  void forceReconnect();

  bool startCall();
  bool acceptCall();
  bool rejectCall();
  bool hangup();
  bool sendVideoState(bool camOn, bool weakPause);

  NetProfile netProfile() const { return netProfile_; }
  NetStatus netStatus() const { return netStatus_; }
  CallState callState() const { return callState_; }
  bool peerConnected() { return peer_.connected(); }
  bool peerCamOn() const { return peerCamOn_; }
  bool peerWeakPause() const { return peerWeakPause_; }
  bool takePeerVideoStateChanged();
  IPAddress peerIpAddress();
  bool hasLanCredentials() const { return lanSsid_.length() > 0 && lanPass_.length() > 0; }
  String activeSsid() const;
  String activeTargetIp() const;
  String ipAddress() const;
  String peerAddressText();
  const String& lastEvent() const { return lastEvent_; }
  const String& remotePeerId() const { return remotePeerId_; }
  const char* profileText() const;
  const char* callStateText() const;

  size_t logCount() const { return logCount_; }
  const char* logEntry(size_t indexFromOldest) const;

 private:
  void applyProfile(NetProfile profile, const char* reasonEvent);
  void closePeer(bool resetCall, const char* reasonEvent);
  void resetCallToIdle(const char* eventText);
  bool dialPeerIfNeeded(uint32_t nowMs, bool logAttempt);
  void acceptIncomingPeer(uint32_t nowMs);
  void onPeerLinkEstablished(uint32_t nowMs, const char* sourceTag);
  bool sendControlMessage(const char* type, const String& callId, const String& targetId);
  bool processRxLine(const char* line, uint32_t nowMs, bool& changed);
  void pushLog(const String& entry);

  WiFiServer server_;
  WiFiClient peer_;

  String lanSsid_;
  String lanPass_;
  String lanPeerIp_;
  String directSsid_;
  String directPass_;
  String directPeerIp_;
  String deviceId_;
  String defaultPeerId_;
  String remotePeerId_;
  String activeCallId_;
  String lastEvent_ = "Ready";

  NetProfile netProfile_ = NetProfile::DirectAp;
  NetStatus netStatus_ = NetStatus::Connecting;
  CallState callState_ = CallState::Idle;
  bool serverStarted_ = false;
  bool wasPeerConnected_ = false;
  bool peerCamOn_ = true;
  bool peerWeakPause_ = false;
  bool peerVideoStateChanged_ = false;

  uint32_t lastWifiBeginMs_ = 0;
  uint32_t lastDialMs_ = 0;
  uint32_t lastHeartbeatTxMs_ = 0;
  uint32_t lastPeerRxMs_ = 0;
  uint32_t stateEnteredMs_ = 0;

  char rxBuf_[512] = {};
  size_t rxLen_ = 0;
  bool rxOverflow_ = false;

  char logs_[kLogCapacity][kLogLineLen] = {};
  size_t logHead_ = 0;
  size_t logCount_ = 0;
};

} // namespace intercom
