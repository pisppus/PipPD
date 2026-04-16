#pragma once

#include <Arduino.h>
#include "PipPD.h"
#include "Protocol.h"

enum CableDiscoveryState : uint8_t
{
  CableDiscoveryIdle = 0,
  CableDiscoveryWaitResponse,
  CableDiscoverySuccess,
  CableDiscoveryNoResponse,
  CableDiscoveryNotAttached,
  CableDiscoveryNotSupported,
  CableDiscoveryBusy,
  CableDiscoveryParseError,
  CableDiscoveryPhyError,
};

enum CableIdentityQuality : uint8_t
{
  CableIdentityUnavailable = 0,
  CableIdentityMarkerAbsent,
  CableIdentityPartial,
  CableIdentityComplete,
};

enum CableDiscoveryTraceEventType : uint8_t
{
  CableTraceNone = 0,
  CableTraceStarted,
  CableTraceRequestSent,
  CableTraceResponseReceived,
  CableTraceIdentityDecoded,
  CableTraceNoResponse,
  CableTraceNotSupported,
  CableTraceBusy,
  CableTraceMarkerAbsent,
  CableTraceParsePartial,
  CableTraceParseError,
  CableTracePhyError,
};

struct CableIdentity
{
  bool valid = false;
  bool responseReceived = false;
  bool markerPresent = false;
  bool identityAck = false;
  bool identityCommandMatch = false;
  bool structuredVdm = false;
  bool hasCableVdo = false;
  bool activeCableVdo1 = false;
  CableProductType productType = CableProductTypeUnknown;
  bool activeCable = false;
  bool passiveCable = false;
  bool modalOperationSupported = false;
  bool usbHostCapable = false;
  bool usbDeviceCapable = false;
  bool hasProductVdo = false;
  bool vbusThroughCable = false;
  bool sbuSupported = false;
  bool sstx1DirectionSupported = false;
  bool sstx2DirectionSupported = false;
  bool ssrx1DirectionSupported = false;
  bool ssrx2DirectionSupported = false;
  CableCurrentCapability currentCapability = CableCurrentDefault;
  CableUsbSpeed usbSpeed = CableUsb2Only;
  CableIdentityQuality quality = CableIdentityUnavailable;
  uint8_t cableLatency = 0;
  uint8_t terminationType = 0;
  uint8_t maximumVbusVoltage = 0;
  bool sopDoublePrimeControllerPresent = false;
  uint16_t vendorId = 0;
  uint16_t productId = 0;
  uint16_t bcdDevice = 0;
  uint32_t xid = 0;
  uint32_t rawVdmHeader = 0;
  uint32_t rawIdHeader = 0;
  uint32_t rawCertStat = 0;
  uint32_t rawProductVdo = 0;
  uint32_t rawCableVdo = 0;
};

struct CableDiscoveryTraceEvent
{
  uint32_t timestampMs = 0;
  CableDiscoveryTraceEventType type = CableTraceNone;
  CableDiscoveryState state = CableDiscoveryIdle;
  uint16_t detail0 = 0;
  uint16_t detail1 = 0;
};

class CableDiscovery
{
public:
  CableDiscovery(PipPD &phy, Protocol &protocol) : phy_(phy), protocol_(protocol) {}

  void setLogStream(Stream *stream) { logStream_ = stream; }

  [[nodiscard]] bool start();
  [[nodiscard]] bool update();

  [[nodiscard]] CableDiscoveryState state() const { return state_; }
  [[nodiscard]] bool busy() const { return state_ == CableDiscoveryWaitResponse; }
  [[nodiscard]] bool finished() const { return state_ != CableDiscoveryIdle && state_ != CableDiscoveryWaitResponse; }
  [[nodiscard]] bool success() const { return state_ == CableDiscoverySuccess; }
  [[nodiscard]] const CableIdentity &result() const { return result_; }
  [[nodiscard]] static bool decodeIdentityResponse(const PdPacket &packet, CableIdentity &identity);

  void clearTrace();
  [[nodiscard]] size_t traceCount() const { return traceCount_; }
  [[nodiscard]] bool traceEvent(size_t index, CableDiscoveryTraceEvent &event) const;
  void printTrace(Stream &stream) const;
  void printSummary(Stream &stream) const;

private:
  static constexpr size_t kTraceCapacity = 12;
  static constexpr uint32_t kResponseTimeoutMs = 45;

  void resetSession();
  void finish(CableDiscoveryState state);
  [[nodiscard]] bool handleMessage(const RxMessage &message);
  [[nodiscard]] bool decodeRuntimeIdentity(const PdPacket &packet);
  void pushTrace(CableDiscoveryTraceEventType type, uint16_t detail0 = 0, uint16_t detail1 = 0);
  void logMessage(const char *format, ...) const;

  [[nodiscard]] static const char *stateName(CableDiscoveryState state);
  [[nodiscard]] static const char *traceName(CableDiscoveryTraceEventType type);
  [[nodiscard]] static const char *qualityName(CableIdentityQuality quality);
  [[nodiscard]] static const char *productTypeName(CableProductType type);
  [[nodiscard]] static const char *currentName(CableCurrentCapability capability);
  [[nodiscard]] static const char *speedName(CableUsbSpeed speed);

  PipPD &phy_;
  Protocol &protocol_;
  Stream *logStream_ = nullptr;
  CableDiscoveryState state_ = CableDiscoveryIdle;
  CableIdentity result_{};
  uint8_t txMessageId_ = 0;
  uint32_t deadlineMs_ = 0;
  bool restoreSopPrime_ = false;
  CableDiscoveryTraceEvent trace_[kTraceCapacity]{};
  size_t traceHead_ = 0;
  size_t traceCount_ = 0;
};
