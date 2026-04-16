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
  Busy,
  NoPdResponse,
  AcceptTimeout,
  RequestRejected,
  RequestWait,
  PsRdyTimeout,
  PpsNotActive,
  PpsRequestInvalid,
  PpsUpdateRejected,
  PpsUpdateTimeout,
  HardResetRecovery,
  Detached,
  RetryLimitReached,
};

enum SinkContractType : uint8_t
{
  NoContract = 0,
  FixedContract,
  PpsContract,
};

enum SinkTraceEventType : uint8_t
{
  TraceNone = 0,
  TraceAttach,
  TraceDetach,
  TraceSourceCaps,
  TraceSelectFixed,
  TraceSelectPps,
  TraceFallbackToFixed,
  TraceRequestSent,
  TraceAccept,
  TraceReject,
  TraceWait,
  TracePsRdy,
  TraceContractReady,
  TracePpsUpdateRequest,
  TracePpsUpdateApplied,
  TracePpsUpdateRejected,
  TracePpsUpdateTimeout,
  TraceHardReset,
  TraceTimeout,
  TraceRetry,
  TraceErrorRecoveryEnter,
  TraceErrorRecoveryExit,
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
  uint16_t preferredVoltageMv = 0;
  uint16_t minCurrentMa = 0;
  uint16_t preferredCurrentMa = 0;
  uint32_t minPowerMw = 0;
  SupplyPreference supply = FixedOnly;
  PowerPreference preference = PreferMaxPower;
};

struct SinkContract
{
  bool valid = false;
  SinkContractType type = NoContract;
  uint8_t objectPosition = 0;
  uint32_t rawPdo = 0;
  uint32_t rawRdo = 0;
  uint16_t voltageMv = 0;
  uint16_t operatingCurrentMa = 0;
  uint16_t maximumCurrentMa = 0;
  uint32_t powerMw = 0;
  uint16_t ppsMinVoltageMv = 0;
  uint16_t ppsMaxVoltageMv = 0;
  uint16_t ppsMaxCurrentMa = 0;
};

struct SinkTraceEvent
{
  uint32_t timestampMs = 0;
  SinkTraceEventType type = TraceNone;
  SinkState state = Idle;
  SinkError error = NoError;
  uint8_t objectPosition = 0;
  uint8_t countOrRetry = 0;
  uint16_t voltageMv = 0;
  uint16_t currentMa = 0;
};

class SinkPolicy
{
public:
  SinkPolicy(PipPD &phy, Protocol &protocol) : phy_(phy), protocol_(protocol) {}

  [[nodiscard]] bool begin(const SinkPreferences &preferences = {});
  void configure(const SinkPreferences &preferences) { preferences_ = preferences; }
  void setLogStream(Stream *stream) { logStream_ = stream; }

  [[nodiscard]] bool update();
  [[nodiscard]] bool evaluateSourceCapabilities(const SourceCapabilities &caps, SinkContract &contract);
  [[nodiscard]] bool requestPps(uint16_t voltageMv, uint16_t currentMa = 0);
  [[nodiscard]] static bool isPpsRequestValid(const ProgrammableSupplyPdo &pdo,
                                              uint16_t voltageMv,
                                              uint16_t currentMa,
                                              uint16_t minCurrentMa = 0);

  [[nodiscard]] SinkState state() const { return state_; }
  [[nodiscard]] const SinkContract &contract() const { return contract_; }
  [[nodiscard]] bool hasContract() const { return contract_.valid; }
  [[nodiscard]] bool isPpsContract() const { return contract_.valid && contract_.type == PpsContract; }
  [[nodiscard]] SinkError lastError() const { return lastError_; }
  [[nodiscard]] const SinkPreferences &preferences() const { return preferences_; }
  [[nodiscard]] const SourceCapabilities &sourceCapabilities() const { return sourceCapabilities_; }
  [[nodiscard]] uint8_t retryCount() const { return retryCount_; }
  void clearTrace();
  [[nodiscard]] size_t traceCount() const { return traceCount_; }
  [[nodiscard]] size_t traceCapacity() const { return kTraceCapacity; }
  [[nodiscard]] bool traceEvent(size_t index, SinkTraceEvent &event) const;
  void printTrace(Stream &stream) const;

private:
  struct FixedSelection
  {
    bool valid = false;
    uint8_t objectPosition = 0;
    uint32_t rawPdo = 0;
    FixedSupplyPdo pdo{};
    uint32_t powerMw = 0;
  };

  struct PpsSelection
  {
    bool valid = false;
    uint8_t objectPosition = 0;
    uint32_t rawPdo = 0;
    ProgrammableSupplyPdo pdo{};
    uint16_t voltageMv = 0;
    uint16_t currentMa = 0;
    uint32_t powerMw = 0;
  };

  enum RequestKind : uint8_t
  {
    NoRequest = 0,
    FixedNegotiationRequest,
    PpsNegotiationRequest,
    PpsUpdateRequest,
  };

  void transitionTo(SinkState nextState);
  void setError(SinkError error);
  void clearNegotiation();
  void enterErrorRecovery(SinkError error, bool sendHardReset);

  [[nodiscard]] bool refreshPhy();
  [[nodiscard]] bool handleReceivedMessage(const RxMessage &message);
  [[nodiscard]] bool handleControlMessage(const PdPacket &packet);
  [[nodiscard]] bool handleDataMessage(const PdPacket &packet);
  [[nodiscard]] bool handleActiveStateTimeout(uint32_t now);
  [[nodiscard]] bool handleDetach(const Status &status, uint32_t now);
  [[nodiscard]] bool handleRx(const Status &status);
  [[nodiscard]] bool handleCapabilitySelectionFailure();
  [[nodiscard]] bool handleRequestSendFailure();
  [[nodiscard]] bool recoverOrRetrySourceCaps(SinkError terminalError);
  [[nodiscard]] bool recoverOrRetryRequest(SinkError terminalError);
  [[nodiscard]] bool finishPpsUpdateFailure(SinkError error, const char *reason);
  [[nodiscard]] bool beginPpsFallback(const char *reason);
  void applyPendingContract();
  void logContractSummary(const char *prefix, const SinkContract &contract) const;
  void logRecovery(SinkError error, bool sendHardReset) const;
  void pushTrace(SinkTraceEventType type,
                 SinkError error = NoError,
                 uint8_t objectPosition = 0,
                 uint8_t countOrRetry = 0,
                 uint16_t voltageMv = 0,
                 uint16_t currentMa = 0);

  [[nodiscard]] bool requestSourceCapabilities();
  [[nodiscard]] bool chooseContract();
  [[nodiscard]] bool prepareFixedContract(const FixedSelection &selection, SinkContract &contract) const;
  [[nodiscard]] bool preparePpsContract(const PpsSelection &selection, uint16_t voltageMv, uint16_t currentMa, SinkContract &contract, bool strict) const;
  [[nodiscard]] bool sendRequest();
  [[nodiscard]] bool buildControlPacket(ControlMessageType type, PdPacket &packet) const;
  [[nodiscard]] bool buildRequestPacket(PdPacket &packet) const;
  [[nodiscard]] bool shouldRetry() const;
  [[nodiscard]] FixedSelection selectFixedPdo() const;
  [[nodiscard]] PpsSelection selectPpsApdo() const;
  [[nodiscard]] bool isBetterFixedChoice(const FixedSelection &candidate, const FixedSelection &current) const;
  [[nodiscard]] static bool isBetterPpsChoice(const PpsSelection &candidate, const PpsSelection &current, PowerPreference preference);
  [[nodiscard]] static const char *requestKindName(RequestKind kind);
  [[nodiscard]] static const char *traceEventName(SinkTraceEventType type);

  void logMessage(const char *format, ...) const;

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
  uint32_t detachSinceMs_ = 0;
  bool sourceCapabilitiesValid_ = false;
  bool allowPpsSelection_ = true;
  RequestKind requestKind_ = NoRequest;
  static constexpr size_t kTraceCapacity = 16;
  SinkTraceEvent trace_[kTraceCapacity]{};
  size_t traceHead_ = 0;
  size_t traceCount_ = 0;
};
