#include "CableDiscovery.h"

#include <stdarg.h>

namespace
{

constexpr uint16_t kUsbPdSid = 0xFF00;

}

bool CableDiscovery::start()
{
  resetSession();

  if (!phy_.attached() || phy_.orientation() == None)
  {
    state_ = CableDiscoveryNotAttached;
    pushTrace(CableTracePhyError);
    logMessage("start failed: port is not attached");
    return false;
  }

  restoreSopPrime_ = !phy_.config().enableSopPrime;
  if ((restoreSopPrime_ && !phy_.enableSopPrime(true)) ||
      !phy_.flushRxFifo() ||
      !phy_.flushTxFifo())
  {
    if (restoreSopPrime_)
    {
      (void)phy_.enableSopPrime(false);
      restoreSopPrime_ = false;
    }
    state_ = CableDiscoveryPhyError;
    pushTrace(CableTracePhyError);
    logMessage("start failed: unable to prepare SOP' path");
    return false;
  }

  PdPacket packet{};
  packet.header.extended = false;
  packet.header.dataObjectCount = 1;
  packet.header.messageId = txMessageId_ & 0x07U;
  packet.header.powerRole = phy_.role() == Source;
  packet.header.specRevision = Rev20;
  packet.header.dataRole = false;
  packet.header.messageType = DataVendorDefined;
  packet.header.isDataMessage = true;

  StructuredVdmHeader header;
  header.vendorId = kUsbPdSid;
  header.version = StructuredVdmVersion10;
  header.commandType = StructuredVdmRequest;
  header.command = VdmDiscoverIdentity;
  packet.objects[0] = Protocol::makeStructuredVdmHeader(header);

  TxResult tx;
  if (!protocol_.transmit(packet, TargetSopPrime, tx))
  {
    state_ = CableDiscoveryPhyError;
    pushTrace(CableTracePhyError);
    logMessage("Discover Identity tx failed");
    return false;
  }

  pushTrace(CableTraceStarted);
  pushTrace(CableTraceRequestSent, static_cast<uint16_t>(tx.frameSize), tx.usedTxOnToken ? 1U : 0U);
  logMessage("Discover Identity sent on SOP'");
  txMessageId_ = static_cast<uint8_t>((txMessageId_ + 1) & 0x07U);
  deadlineMs_ = millis() + kResponseTimeoutMs;
  state_ = CableDiscoveryWaitResponse;
  return true;
}

bool CableDiscovery::update()
{
  if (state_ == CableDiscoveryIdle || finished())
  {
    return true;
  }

  if (!phy_.update())
  {
    state_ = CableDiscoveryPhyError;
    pushTrace(CableTracePhyError);
    logMessage("phy update failed");
    finish(CableDiscoveryPhyError);
    return false;
  }

  if (!phy_.attached())
  {
    logMessage("discovery aborted: port detached");
    finish(CableDiscoveryNotAttached);
    return true;
  }

  if (!phy_.status().rxEmpty)
  {
    RxMessage message;
    if (!protocol_.receiveMessage(message))
    {
      pushTrace(CableTraceParseError);
      logMessage("rx parse failed during cable discovery");
      finish(CableDiscoveryParseError);
      return false;
    }

    return handleMessage(message);
  }

  if (state_ == CableDiscoveryWaitResponse && millis() >= deadlineMs_)
  {
    pushTrace(CableTraceNoResponse);
    logMessage("no SOP' identity response");
    finish(CableDiscoveryNoResponse);
  }

  return true;
}

void CableDiscovery::clearTrace()
{
  traceHead_ = 0;
  traceCount_ = 0;
  memset(trace_, 0, sizeof(trace_));
}

bool CableDiscovery::traceEvent(size_t index, CableDiscoveryTraceEvent &event) const
{
  if (index >= traceCount_)
  {
    return false;
  }

  const auto oldest = (traceHead_ + kTraceCapacity - traceCount_) % kTraceCapacity;
  event = trace_[(oldest + index) % kTraceCapacity];
  return true;
}

void CableDiscovery::printTrace(Stream &stream) const
{
  stream.println(F("CableDiscovery trace:"));
  if (traceCount_ == 0)
  {
    stream.println(F("  (empty)"));
    return;
  }

  for (size_t index = 0; index < traceCount_; ++index)
  {
    CableDiscoveryTraceEvent event;
    if (!traceEvent(index, event))
    {
      continue;
    }

    stream.printf("  [%lu] %s state=%s d0=%u d1=%u\n",
                  static_cast<unsigned long>(event.timestampMs),
                  traceName(event.type),
                  stateName(event.state),
                  static_cast<unsigned>(event.detail0),
                  static_cast<unsigned>(event.detail1));
  }
}

void CableDiscovery::printSummary(Stream &stream) const
{
  stream.printf("Cable discovery state: %s\n", stateName(state_));
  if (!result_.valid)
  {
    stream.println(F("Cable identity: unavailable"));
    return;
  }

  stream.printf("Cable identity: %s, %s, quality %s, current %s, speed %s\n",
                productTypeName(result_.productType),
                result_.activeCable ? "active" : (result_.passiveCable ? "passive" : "unknown"),
                qualityName(result_.quality),
                currentName(result_.currentCapability),
                speedName(result_.usbSpeed));
  stream.printf("VID:PID %04X:%04X bcd %04X XID 0x%08lX\n",
                result_.vendorId,
                result_.productId,
                result_.bcdDevice,
                static_cast<unsigned long>(result_.xid));
  if (result_.hasCableVdo) {
    stream.printf("Cable flags: VBUS %s, SBU %s, SOP'' ctrl %s\n",
                  result_.vbusThroughCable ? "yes" : "no",
                  result_.sbuSupported ? "yes" : "no",
                  result_.sopDoublePrimeControllerPresent ? "yes" : "no");
  }
}

void CableDiscovery::resetSession()
{
  state_ = CableDiscoveryIdle;
  result_ = {};
  deadlineMs_ = 0;
  restoreSopPrime_ = false;
  clearTrace();
}

void CableDiscovery::finish(CableDiscoveryState state)
{
  state_ = state;
  if (restoreSopPrime_)
  {
    (void)phy_.enableSopPrime(false);
    restoreSopPrime_ = false;
  }
}

bool CableDiscovery::handleMessage(const RxMessage &message)
{
  if (message.packetType != PacketSopPrime)
  {
    return true;
  }

  if (!Protocol::isStructuredVdmMessage(message.packet))
  {
    return true;
  }

  const auto header = Protocol::parseStructuredVdmHeader(message.packet.objects[0]);
  if (header.command != VdmDiscoverIdentity)
  {
    return true;
  }

  pushTrace(CableTraceResponseReceived, message.packet.header.dataObjectCount);

  switch (header.commandType)
  {
  case StructuredVdmAck:
    return decodeRuntimeIdentity(message.packet);
  case StructuredVdmNak:
    pushTrace(CableTraceNotSupported);
    logMessage("Discover Identity returned NAK");
    finish(CableDiscoveryNotSupported);
    return true;
  case StructuredVdmBusy:
    pushTrace(CableTraceBusy);
    logMessage("Discover Identity returned BUSY");
    finish(CableDiscoveryBusy);
    return true;
  case StructuredVdmRequest:
    break;
  }

  pushTrace(CableTraceParseError);
  logMessage("unexpected VDM response type");
  finish(CableDiscoveryParseError);
  return false;
}

bool CableDiscovery::decodeIdentityResponse(const PdPacket &packet, CableIdentity &identity)
{
  identity = {};
  identity.responseReceived = true;

  if (!Protocol::isStructuredVdmMessage(packet) || packet.header.dataObjectCount < 1)
  {
    return false;
  }

  identity.rawVdmHeader = packet.objects[0];
  const auto vdmHeader = Protocol::parseStructuredVdmHeader(packet.objects[0]);
  identity.structuredVdm = true;
  identity.identityCommandMatch = vdmHeader.command == VdmDiscoverIdentity;
  identity.identityAck = vdmHeader.commandType == StructuredVdmAck;
  if (!identity.identityCommandMatch || !identity.identityAck)
  {
    return false;
  }

  if (packet.header.dataObjectCount < 4)
  {
    return false;
  }

  identity.rawIdHeader = packet.objects[1];
  identity.rawCertStat = packet.objects[2];

  const auto idHeader = Protocol::parseIdHeaderVdo(packet.objects[1]);
  const auto cert = Protocol::parseCertStatVdo(packet.objects[2]);

  identity.vendorId = idHeader.vendorId;
  identity.productType = idHeader.productType;
  identity.modalOperationSupported = idHeader.modalOperationSupported;
  identity.usbHostCapable = idHeader.usbHostCapable;
  identity.usbDeviceCapable = idHeader.usbDeviceCapable;
  identity.xid = cert.xid;
  identity.markerPresent = idHeader.productType == CableProductTypePassive ||
                           idHeader.productType == CableProductTypeActive;
  identity.passiveCable = idHeader.productType == CableProductTypePassive;
  identity.activeCable = idHeader.productType == CableProductTypeActive;

  if (!identity.markerPresent)
  {
    identity.valid = true;
    identity.quality = CableIdentityMarkerAbsent;
    return true;
  }

  size_t cableVdoIndex = 3;
  if (packet.header.dataObjectCount >= 5)
  {
    identity.hasProductVdo = true;
    identity.rawProductVdo = packet.objects[3];
    const auto product = Protocol::parseProductVdo(packet.objects[3]);
    identity.productId = product.productId;
    identity.bcdDevice = product.bcdDevice;
    cableVdoIndex = 4;
  }

  if (cableVdoIndex >= packet.header.dataObjectCount)
  {
    identity.valid = true;
    identity.quality = CableIdentityPartial;
    return true;
  }

  identity.hasCableVdo = true;
  identity.rawCableVdo = packet.objects[cableVdoIndex];
  const auto cable = Protocol::parseCableVdo(identity.rawCableVdo, identity.productType);
  identity.cableLatency = cable.cableLatency;
  identity.terminationType = cable.terminationType;
  identity.maximumVbusVoltage = cable.maximumVbusVoltage;
  identity.currentCapability = cable.currentCapability;
  identity.usbSpeed = cable.usbSpeed;
  identity.sopDoublePrimeControllerPresent = cable.sopDoublePrimeControllerPresent;
  identity.activeCableVdo1 = identity.activeCable;
  identity.vbusThroughCable = ((identity.rawCableVdo >> 4) & 0x01U) != 0;
  identity.sbuSupported = ((identity.rawCableVdo >> 8) & 0x01U) != 0;
  identity.sstx1DirectionSupported = ((identity.rawCableVdo >> 15) & 0x01U) != 0;
  identity.sstx2DirectionSupported = ((identity.rawCableVdo >> 16) & 0x01U) != 0;
  identity.ssrx1DirectionSupported = ((identity.rawCableVdo >> 17) & 0x01U) != 0;
  identity.ssrx2DirectionSupported = ((identity.rawCableVdo >> 18) & 0x01U) != 0;
  identity.valid = true;
  identity.quality = CableIdentityComplete;

  return true;
}

bool CableDiscovery::decodeRuntimeIdentity(const PdPacket &packet)
{
  CableIdentity decoded;
  if (!decodeIdentityResponse(packet, decoded))
  {
    pushTrace(CableTraceParseError, packet.header.dataObjectCount);
    logMessage("identity response parse failed");
    finish(CableDiscoveryParseError);
    return false;
  }

  result_ = decoded;

  if (result_.quality == CableIdentityMarkerAbsent)
  {
    pushTrace(CableTraceMarkerAbsent);
    logMessage("identity ACK received but no cable marker detected");
    finish(CableDiscoverySuccess);
    return true;
  }

  if (result_.quality == CableIdentityPartial)
  {
    pushTrace(CableTraceParsePartial, packet.header.dataObjectCount);
    logMessage("identity decoded partially: cable VDO missing");
    finish(CableDiscoverySuccess);
    return true;
  }

  pushTrace(CableTraceIdentityDecoded,
            result_.vendorId,
            static_cast<uint16_t>((static_cast<uint16_t>(result_.currentCapability) << 8) |
                                  static_cast<uint16_t>(result_.usbSpeed)));
  logMessage("identity decoded: %s cable, quality %s, current %s, speed %s",
             productTypeName(result_.productType),
             qualityName(result_.quality),
             currentName(result_.currentCapability),
             speedName(result_.usbSpeed));
  finish(CableDiscoverySuccess);
  return true;
}

void CableDiscovery::pushTrace(CableDiscoveryTraceEventType type, uint16_t detail0, uint16_t detail1)
{
  trace_[traceHead_] = {
      .timestampMs = millis(),
      .type = type,
      .state = state_,
      .detail0 = detail0,
      .detail1 = detail1,
  };
  traceHead_ = (traceHead_ + 1) % kTraceCapacity;
  if (traceCount_ < kTraceCapacity)
  {
    ++traceCount_;
  }
}

void CableDiscovery::logMessage(const char *format, ...) const
{
  if (logStream_ == nullptr)
  {
    return;
  }

  char buffer[128]{};
  va_list args;
  va_start(args, format);
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);

  logStream_->print(F("[CableDiscovery] "));
  logStream_->println(buffer);
}

const char *CableDiscovery::stateName(CableDiscoveryState state)
{
  switch (state)
  {
  case CableDiscoveryIdle:
    return "Idle";
  case CableDiscoveryWaitResponse:
    return "WaitResponse";
  case CableDiscoverySuccess:
    return "Success";
  case CableDiscoveryNoResponse:
    return "NoResponse";
  case CableDiscoveryNotAttached:
    return "NotAttached";
  case CableDiscoveryNotSupported:
    return "NotSupported";
  case CableDiscoveryBusy:
    return "Busy";
  case CableDiscoveryParseError:
    return "ParseError";
  case CableDiscoveryPhyError:
    return "PhyError";
  }

  return "Unknown";
}

const char *CableDiscovery::traceName(CableDiscoveryTraceEventType type)
{
  switch (type)
  {
  case CableTraceNone:
    return "None";
  case CableTraceStarted:
    return "Started";
  case CableTraceRequestSent:
    return "RequestSent";
  case CableTraceResponseReceived:
    return "Response";
  case CableTraceIdentityDecoded:
    return "Decoded";
  case CableTraceNoResponse:
    return "NoResponse";
  case CableTraceNotSupported:
    return "NotSupported";
  case CableTraceBusy:
    return "Busy";
  case CableTraceMarkerAbsent:
    return "MarkerAbsent";
  case CableTraceParsePartial:
    return "ParsePartial";
  case CableTraceParseError:
    return "ParseError";
  case CableTracePhyError:
    return "PhyError";
  }

  return "Unknown";
}

const char *CableDiscovery::qualityName(CableIdentityQuality quality)
{
  switch (quality)
  {
  case CableIdentityUnavailable:
    return "unavailable";
  case CableIdentityMarkerAbsent:
    return "marker-absent";
  case CableIdentityPartial:
    return "partial";
  case CableIdentityComplete:
    return "complete";
  }

  return "unknown";
}

const char *CableDiscovery::productTypeName(CableProductType type)
{
  switch (type)
  {
  case CableProductTypePassive:
    return "passive";
  case CableProductTypeActive:
    return "active";
  case CableProductTypeVpd:
    return "vpd";
  case CableProductTypeUnknown:
    break;
  }

  return "unknown";
}

const char *CableDiscovery::currentName(CableCurrentCapability capability)
{
  switch (capability)
  {
  case CableCurrentDefault:
    return "default";
  case CableCurrent3A:
    return "3A";
  case CableCurrent5A:
    return "5A";
  case CableCurrentReserved:
    return "reserved";
  }

  return "unknown";
}

const char *CableDiscovery::speedName(CableUsbSpeed speed)
{
  switch (speed)
  {
  case CableUsb2Only:
    return "USB2";
  case CableUsb32Gen1:
    return "USB 3.2 Gen1";
  case CableUsb32Gen2:
    return "USB 3.2/4 Gen2";
  case CableUsb4Gen3:
    return "USB4 Gen3";
  case CableUsbSpeedReserved4:
  case CableUsbSpeedReserved5:
  case CableUsbSpeedReserved6:
  case CableUsbSpeedReserved7:
    break;
  }

  return "reserved";
}
