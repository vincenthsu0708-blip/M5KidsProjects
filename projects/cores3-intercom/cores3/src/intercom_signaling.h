#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <cstddef>
#include <cstdint>

namespace intercom {

class IntercomSignaling {
 public:
  enum class NetMode {
    SoftAp,
    StaConnecting,
    StaConnected
  };

  enum class CallState {
    Idle,
    Calling,
    Ringing,
    Connected
  };

  IntercomSignaling();

  bool begin(
      const char* staSsid,
      const char* staPass,
      const char* apSsid,
      const char* apPass,
      const char* deviceId,
      const char* peerId,
      const char* peerIp);

  bool update(uint32_t nowMs);
  void toggleNetMode();

  bool startCall();
  bool acceptCall();
  bool rejectCall();
  bool hangup();
  bool sendVideoState(bool camOn, bool weakPause);

  NetMode netMode() const { return netMode_; }
  CallState callState() const { return callState_; }
  bool peerConnected() { return peer_.connected(); }
  bool peerCamOn() const { return peerCamOn_; }
  bool peerWeakPause() const { return peerWeakPause_; }
  bool takePeerVideoStateChanged();
  IPAddress peerIpAddress();
  bool hasStaCredentials() const { return staSsid_.length() > 0 && staPass_.length() > 0; }
  String ipAddress() const;
  String peerLabel();
  const String& lastEvent() const { return lastEvent_; }
  const char* callStateText() const;
  const char* netModeText() const;

 private:
  void startStaMode();
  void startSoftApMode(const char* reasonEvent);
  void closePeer(bool resetCall, const char* reasonEvent);
  bool sendControlMessage(const char* type, const String& callId, const String& targetId);
  bool processRxLine(const char* line, uint32_t nowMs, bool& changed);
  void resetCallToIdle(const char* eventText);

  WiFiServer server_;
  WiFiClient peer_;

  String staSsid_;
  String staPass_;
  String apSsid_;
  String apPass_;
  String deviceId_;
  String defaultPeerId_;
  String remotePeerId_;
  String peerIp_;
  String activeCallId_;
  String lastEvent_ = "Ready";

  NetMode netMode_ = NetMode::SoftAp;
  CallState callState_ = CallState::Idle;
  bool serverStarted_ = false;
  bool wasPeerConnected_ = false;
  bool peerCamOn_ = true;
  bool peerWeakPause_ = false;
  bool peerVideoStateChanged_ = false;

  uint32_t staConnectStartMs_ = 0;
  uint32_t lastHeartbeatTxMs_ = 0;
  uint32_t lastPeerRxMs_ = 0;
  uint32_t stateEnteredMs_ = 0;

  char rxBuf_[512] = {};
  size_t rxLen_ = 0;
  bool rxOverflow_ = false;
};

} // namespace intercom
