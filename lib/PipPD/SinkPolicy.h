#pragma once

#include <Arduino.h>
#include "PipPD.h"
#include "Protocol.h"

enum SinkState : uint8_t
{
  Idle = 0,
  Unattached,
  WaitAttach,
  WaitSourceCaps,
  EvaluateCapabilities,
  SendRequest,
  WaitAccept,
  WaitPsRdy,
  Ready,
  ErrorRecovery,
};

enum SinkError : uint8_t
{
  NoError = 0,
  PhyFailure,
  ProtocolFailure,
  SourceCapsTimeout,
  InvalidSourceCaps,
  NoMatchingPdo,
  RequestTransmitFailed,
  AcceptTimeout,
  RequestRejected,
  RequestWait,
  PsRdyTimeout,
  HardResetRecovery,
  Detached,
  RetryLimitReached,
};

enum SupplyPreference : uint8_t
{
  FixedOnly = 0,
  PreferPps,
};

enum PowerPreference : uint8_t
{
  PreferMaxPower = 0,
  PreferMaxVoltage,
  PreferMaxCurrent,
};

struct SinkPreferences
{
  uint16_t minVoltageMv = 5000;
  uint16_t maxVoltageMv = 20000;
  uint16_t minCurrentMa = 0;
  uint32_t minPowerMw = 0;
  SupplyPreference supply = FixedOnly;
  PowerPreference preference = PreferMaxPower;
};

struct SinkContract
{
  bool valid = false;
  bool pps = false;
  uint8_t objectPosition = 0;
  uint32_t rawPdo = 0;
  uint32_t rawRdo = 0;
  uint16_t voltageMv = 0;
  uint16_t operatingCurrentMa = 0;
  uint16_t maximumCurrentMa = 0;
  uint32_t powerMw = 0;
};

class SinkPolicy
{
public:
  SinkPolicy(PipPD &phy, Protocol &protocol) : phy_(phy), protocol_(protocol) {}

  [[nodiscard]] bool begin(const SinkPreferences &preferences = {});
  void configure(const SinkPreferences &preferences) { preferences_ = preferences; }
  void setLogStream(Stream *stream) { logStream_ = stream; }

  [[nodiscard]] bool update();

  [[nodiscard]] SinkState state() const { return state_; }
  [[nodiscard]] const SinkContract &contract() const { return contract_; }
  [[nodiscard]] bool hasContract() const { return contract_.valid; }
  [[nodiscard]] SinkError lastError() const { return lastError_; }
  [[nodiscard]] const SinkPreferences &preferences() const { return preferences_; }
  [[nodiscard]] const SourceCapabilities &sourceCapabilities() const { return sourceCapabilities_; }
  [[nodiscard]] uint8_t retryCount() const { return retryCount_; }

private:
  struct FixedSelection
  {
    bool valid = false;
    uint8_t objectPosition = 0;
    uint32_t rawPdo = 0;
    FixedSupplyPdo pdo{};
    uint32_t powerMw = 0;
  };

  void transitionTo(SinkState nextState);
  void setError(SinkError error);
  void clearNegotiation();
  void enterErrorRecovery(SinkError error, bool sendHardReset);

  [[nodiscard]] bool refreshPhy();
  [[nodiscard]] bool handleReceivedMessage(const RxMessage &message);
  [[nodiscard]] bool handleControlMessage(const PdPacket &packet);
  [[nodiscard]] bool handleDataMessage(const PdPacket &packet);

  [[nodiscard]] bool requestSourceCapabilities();
  [[nodiscard]] bool chooseContract();
  [[nodiscard]] bool sendRequest();
  [[nodiscard]] bool buildControlPacket(ControlMessageType type, PdPacket &packet) const;
  [[nodiscard]] bool buildRequestPacket(PdPacket &packet) const;
  [[nodiscard]] bool shouldRetry() const;
  [[nodiscard]] FixedSelection selectFixedPdo() const;
  [[nodiscard]] static bool isBetterFixedChoice(const FixedSelection &candidate, const FixedSelection &current, PowerPreference preference);

  void logMessage(const char *format, ...);

  PipPD &phy_;
  Protocol &protocol_;
  SinkPreferences preferences_{};
  SinkContract contract_{};
  SinkContract pendingContract_{};
  SourceCapabilities sourceCapabilities_{};
  Stream *logStream_ = nullptr;
  SinkState state_ = Idle;
  SinkError lastError_ = NoError;
  uint8_t txMessageId_ = 0;
  uint8_t retryCount_ = 0;
  uint32_t deadlineMs_ = 0;
  bool sourceCapabilitiesValid_ = false;
};
