#include "Protocol.h"
#include "Registers.h"

namespace
{

  using namespace pippd_detail;

  constexpr size_t kHeaderSize = 2;
  constexpr size_t kExtendedHeaderSize = 2;
  constexpr size_t kObjectSize = 4;
  constexpr size_t kMaxObjects = 7;
  constexpr size_t kMaxPayloadSize = kHeaderSize + (kMaxObjects * kObjectSize);
  constexpr size_t kMaxExtendedDataSize = (kMaxObjects * kObjectSize) - kExtendedHeaderSize;
  constexpr size_t kSopTokenCount = 4;
  constexpr size_t kTrailerTokenCount = 2;
  constexpr size_t kRxCrcSize = 4;
  constexpr uint8_t kRxTokenMask = 0xE0;
  constexpr uint8_t kRxTokenSop = 0xE0;
  constexpr uint8_t kRxTokenSopPrime = 0xC0;
  constexpr uint8_t kRxTokenSopDoublePrime = 0xA0;
  constexpr uint8_t kRxTokenSopPrimeDebug = 0x80;
  constexpr uint8_t kRxTokenSopDoublePrimeDebug = 0x60;
  constexpr uint16_t kUsbPdSid = 0xFF00;

}

uint16_t Protocol::encodeHeader(const MessageHeader &header)
{
  return static_cast<uint16_t>((header.extended ? 1U : 0U) << 15) |
         static_cast<uint16_t>((header.dataObjectCount & 0x07U) << 12) |
         static_cast<uint16_t>((header.messageId & 0x07U) << 9) |
         static_cast<uint16_t>((header.powerRole ? 1U : 0U) << 8) |
         static_cast<uint16_t>((static_cast<uint8_t>(header.specRevision) & 0x03U) << 6) |
         static_cast<uint16_t>((header.dataRole ? 1U : 0U) << 5) |
         static_cast<uint16_t>(header.messageType & 0x1FU);
}

MessageHeader Protocol::decodeHeader(uint16_t rawHeader)
{
  return {
      .extended = ((rawHeader >> 15) & 0x01U) != 0,
      .dataObjectCount = static_cast<uint8_t>((rawHeader >> 12) & 0x07U),
      .messageId = static_cast<uint8_t>((rawHeader >> 9) & 0x07U),
      .powerRole = ((rawHeader >> 8) & 0x01U) != 0,
      .specRevision = static_cast<SpecRevision>((rawHeader >> 6) & 0x03U),
      .dataRole = ((rawHeader >> 5) & 0x01U) != 0,
      .messageType = static_cast<uint8_t>(rawHeader & 0x1FU),
      .isDataMessage = ((rawHeader >> 12) & 0x07U) != 0,
  };
}

uint16_t Protocol::encodeExtendedHeader(const ExtendedHeader &header)
{
  return static_cast<uint16_t>((header.chunked ? 1U : 0U) << 15) |
         static_cast<uint16_t>((header.chunkNumber & 0x0FU) << 11) |
         static_cast<uint16_t>((header.requestChunk ? 1U : 0U) << 10) |
         static_cast<uint16_t>(header.dataSize & 0x01FFU);
}

ExtendedHeader Protocol::decodeExtendedHeader(uint16_t rawHeader)
{
  return {
      .chunked = ((rawHeader >> 15) & 0x01U) != 0,
      .chunkNumber = static_cast<uint8_t>((rawHeader >> 11) & 0x0FU),
      .requestChunk = ((rawHeader >> 10) & 0x01U) != 0,
      .dataSize = static_cast<uint16_t>(rawHeader & 0x01FFU),
  };
}

ControlMessageType Protocol::controlType(const PdPacket &packet)
{
  return static_cast<ControlMessageType>(packet.header.messageType);
}

DataMessageType Protocol::dataType(const PdPacket &packet)
{
  return static_cast<DataMessageType>(packet.header.messageType);
}

ExtendedMessageType Protocol::extendedType(const PdPacket &packet)
{
  return static_cast<ExtendedMessageType>(packet.header.messageType);
}

PowerDataObjectType Protocol::pdoType(uint32_t rawPdo)
{
  return static_cast<PowerDataObjectType>((rawPdo >> 30) & 0x03U);
}

uint32_t Protocol::makeStructuredVdmHeader(const StructuredVdmHeader &header)
{
  return (static_cast<uint32_t>(header.vendorId) << 16) |
         (1UL << 15) |
         ((static_cast<uint32_t>(header.version) & 0x03U) << 13) |
         ((static_cast<uint32_t>(header.objectPosition) & 0x07U) << 8) |
         ((static_cast<uint32_t>(header.commandType) & 0x03U) << 6) |
         (static_cast<uint32_t>(header.command) & 0x1FU);
}

StructuredVdmHeader Protocol::parseStructuredVdmHeader(uint32_t rawHeader)
{
  return {
      .vendorId = static_cast<uint16_t>((rawHeader >> 16) & 0xFFFFU),
      .version = static_cast<StructuredVdmVersion>((rawHeader >> 13) & 0x03U),
      .objectPosition = static_cast<uint8_t>((rawHeader >> 8) & 0x07U),
      .commandType = static_cast<StructuredVdmCommandType>((rawHeader >> 6) & 0x03U),
      .command = static_cast<StructuredVdmCommand>(rawHeader & 0x1FU),
  };
}

IdHeaderVdo Protocol::parseIdHeaderVdo(uint32_t rawVdo)
{
  return {
      .vendorId = static_cast<uint16_t>(rawVdo & 0xFFFFU),
      .productType = static_cast<CableProductType>((rawVdo >> 27) & 0x07U),
      .usbHostCapable = ((rawVdo >> 31) & 0x01U) != 0,
      .usbDeviceCapable = ((rawVdo >> 30) & 0x01U) != 0,
      .modalOperationSupported = ((rawVdo >> 26) & 0x01U) != 0,
  };
}

CertStatVdo Protocol::parseCertStatVdo(uint32_t rawVdo)
{
  return {
      .xid = rawVdo,
  };
}

ProductVdo Protocol::parseProductVdo(uint32_t rawVdo)
{
  return {
      .productId = static_cast<uint16_t>((rawVdo >> 16) & 0xFFFFU),
      .bcdDevice = static_cast<uint16_t>(rawVdo & 0xFFFFU),
  };
}

CableVdo Protocol::parseCableVdo(uint32_t rawVdo, CableProductType productType)
{
  CableVdo cable{};
  cable.hardwareVersion = static_cast<uint8_t>((rawVdo >> 28) & 0x0FU);
  cable.firmwareVersion = static_cast<uint8_t>((rawVdo >> 24) & 0x0FU);
  cable.cableLatency = static_cast<uint8_t>((rawVdo >> 13) & 0x0FU);
  cable.terminationType = static_cast<uint8_t>((rawVdo >> 11) & 0x03U);
  cable.currentCapability = static_cast<CableCurrentCapability>((rawVdo >> 5) & 0x03U);
  cable.usbSpeed = static_cast<CableUsbSpeed>(rawVdo & 0x07U);

  if (productType == CableProductTypeActive)
  {
    cable.maximumVbusVoltage = static_cast<uint8_t>((rawVdo >> 9) & 0x03U);
    cable.sopDoublePrimeControllerPresent = ((rawVdo >> 3) & 0x01U) != 0;
  }
  else
  {
    cable.maximumVbusVoltage = static_cast<uint8_t>((rawVdo >> 9) & 0x03U);
    cable.sopDoublePrimeControllerPresent = ((rawVdo >> 3) & 0x01U) != 0;
  }

  return cable;
}

uint32_t Protocol::makeFixedSourcePdo(const FixedSupplyPdo &pdo)
{
  return (static_cast<uint32_t>(FixedSupply) << 30) |
         (static_cast<uint32_t>(pdo.dualRolePower) << 29) |
         (static_cast<uint32_t>(pdo.usbSuspendSupported) << 28) |
         (static_cast<uint32_t>(pdo.unconstrainedPower) << 27) |
         (static_cast<uint32_t>(pdo.usbCommunicationsCapable) << 26) |
         (static_cast<uint32_t>(pdo.dualRoleData) << 25) |
         (static_cast<uint32_t>(pdo.unchunkedExtended) << 24) |
         (static_cast<uint32_t>((pdo.voltageMv / 50U) & 0x03FFU) << 10) |
         static_cast<uint32_t>((pdo.currentMa / 10U) & 0x03FFU);
}

FixedSupplyPdo Protocol::parseFixedSourcePdo(uint32_t rawPdo)
{
  return {
      .voltageMv = static_cast<uint16_t>(((rawPdo >> 10) & 0x03FFU) * 50U),
      .currentMa = static_cast<uint16_t>((rawPdo & 0x03FFU) * 10U),
      .dualRolePower = ((rawPdo >> 29) & 0x01U) != 0,
      .usbSuspendSupported = ((rawPdo >> 28) & 0x01U) != 0,
      .unconstrainedPower = ((rawPdo >> 27) & 0x01U) != 0,
      .usbCommunicationsCapable = ((rawPdo >> 26) & 0x01U) != 0,
      .dualRoleData = ((rawPdo >> 25) & 0x01U) != 0,
      .unchunkedExtended = ((rawPdo >> 24) & 0x01U) != 0,
  };
}

uint32_t Protocol::makeProgrammableSupplyPdo(const ProgrammableSupplyPdo &pdo)
{
  return (static_cast<uint32_t>(Augmented) << 30) |
         (static_cast<uint32_t>(0x00U) << 28) |
         (static_cast<uint32_t>(pdo.powerLimited) << 27) |
         (static_cast<uint32_t>((pdo.maxVoltageMv / 100U) & 0xFFU) << 17) |
         (static_cast<uint32_t>((pdo.minVoltageMv / 100U) & 0xFFU) << 8) |
         static_cast<uint32_t>((pdo.maxCurrentMa / 50U) & 0x7FU);
}

ProgrammableSupplyPdo Protocol::parseProgrammableSupplyPdo(uint32_t rawPdo)
{
  return {
      .minVoltageMv = static_cast<uint16_t>(((rawPdo >> 8) & 0xFFU) * 100U),
      .maxVoltageMv = static_cast<uint16_t>(((rawPdo >> 17) & 0xFFU) * 100U),
      .maxCurrentMa = static_cast<uint16_t>((rawPdo & 0x7FU) * 50U),
      .powerLimited = ((rawPdo >> 27) & 0x01U) != 0,
  };
}

uint32_t Protocol::makeFixedRequest(const FixedRequestDataObject &rdo)
{
  return (static_cast<uint32_t>(rdo.objectPosition & 0x0FU) << 28) |
         (static_cast<uint32_t>(rdo.unchunkedExtended) << 23) |
         (static_cast<uint32_t>(rdo.noUsbSuspend) << 24) |
         (static_cast<uint32_t>(rdo.usbCommunicationsCapable) << 25) |
         (static_cast<uint32_t>(rdo.capabilityMismatch) << 26) |
         (static_cast<uint32_t>((rdo.maximumCurrentMa / 10U) & 0x03FFU) << 10) |
         static_cast<uint32_t>((rdo.operatingCurrentMa / 10U) & 0x03FFU);
}

FixedRequestDataObject Protocol::parseFixedRequest(uint32_t rawRdo)
{
  return {
      .objectPosition = static_cast<uint8_t>((rawRdo >> 28) & 0x0FU),
      .operatingCurrentMa = static_cast<uint16_t>((rawRdo & 0x03FFU) * 10U),
      .maximumCurrentMa = static_cast<uint16_t>(((rawRdo >> 10) & 0x03FFU) * 10U),
      .capabilityMismatch = ((rawRdo >> 26) & 0x01U) != 0,
      .usbCommunicationsCapable = ((rawRdo >> 25) & 0x01U) != 0,
      .noUsbSuspend = ((rawRdo >> 24) & 0x01U) != 0,
      .unchunkedExtended = ((rawRdo >> 23) & 0x01U) != 0,
  };
}

uint32_t Protocol::makePpsRequest(const PpsRequestDataObject &rdo)
{
  return (static_cast<uint32_t>(rdo.objectPosition & 0x0FU) << 28) |
         (static_cast<uint32_t>(rdo.unchunkedExtended) << 23) |
         (static_cast<uint32_t>(rdo.noUsbSuspend) << 24) |
         (static_cast<uint32_t>(rdo.usbCommunicationsCapable) << 25) |
         (static_cast<uint32_t>(rdo.capabilityMismatch) << 26) |
         (static_cast<uint32_t>((rdo.outputVoltageMv / 20U) & 0x07FFU) << 9) |
         static_cast<uint32_t>((rdo.operatingCurrentMa / 50U) & 0x7FU);
}

PpsRequestDataObject Protocol::parsePpsRequest(uint32_t rawRdo)
{
  return {
      .objectPosition = static_cast<uint8_t>((rawRdo >> 28) & 0x0FU),
      .outputVoltageMv = static_cast<uint16_t>(((rawRdo >> 9) & 0x07FFU) * 20U),
      .operatingCurrentMa = static_cast<uint16_t>((rawRdo & 0x7FU) * 50U),
      .capabilityMismatch = ((rawRdo >> 26) & 0x01U) != 0,
      .usbCommunicationsCapable = ((rawRdo >> 25) & 0x01U) != 0,
      .noUsbSuspend = ((rawRdo >> 24) & 0x01U) != 0,
      .unchunkedExtended = ((rawRdo >> 23) & 0x01U) != 0,
  };
}

uint32_t Protocol::makeAlertDataObject(const AlertDataObject &alert)
{
  return (static_cast<uint32_t>(alert.fixedBatteriesChanged & 0x0FU) << 24) |
         (static_cast<uint32_t>(alert.hotSwappableBatteriesChanged & 0x0FU) << 20) |
         (static_cast<uint32_t>(alert.batteryStatusChangeEvent) << 15) |
         (static_cast<uint32_t>(alert.ocpEvent) << 14) |
         (static_cast<uint32_t>(alert.otpEvent) << 13) |
         (static_cast<uint32_t>(alert.operatingConditionChange) << 12) |
         (static_cast<uint32_t>(alert.sourceInputChange) << 11) |
         (static_cast<uint32_t>(alert.ovpEvent) << 10);
}

AlertDataObject Protocol::parseAlertDataObject(uint32_t rawAdo)
{
  return {
      .fixedBatteriesChanged = static_cast<uint8_t>((rawAdo >> 24) & 0x0FU),
      .hotSwappableBatteriesChanged = static_cast<uint8_t>((rawAdo >> 20) & 0x0FU),
      .batteryStatusChangeEvent = ((rawAdo >> 15) & 0x01U) != 0,
      .ocpEvent = ((rawAdo >> 14) & 0x01U) != 0,
      .otpEvent = ((rawAdo >> 13) & 0x01U) != 0,
      .operatingConditionChange = ((rawAdo >> 12) & 0x01U) != 0,
      .sourceInputChange = ((rawAdo >> 11) & 0x01U) != 0,
      .ovpEvent = ((rawAdo >> 10) & 0x01U) != 0,
  };
}

bool Protocol::buildStatusData(StatusDataBlock status, PdPacket &packet, const MessageHeader &header)
{
  packet = {};
  packet.header = header;
  packet.header.extended = true;
  packet.header.isDataMessage = true;
  packet.header.messageType = ExtStatus;
  packet.extendedHeader.chunked = false;
  packet.extendedHeader.chunkNumber = 0;
  packet.extendedHeader.requestChunk = false;
  packet.extendedHeader.dataSize = 6;
  packet.extendedDataSize = 6;
  packet.extendedData[0] = status.internalTemperaturePresent ? status.internalTemperatureC : 0;
  packet.extendedData[1] = status.presentInput;
  packet.extendedData[2] = status.presentBatteryInput;
  packet.extendedData[3] = status.eventFlags;
  packet.extendedData[4] = status.temperatureStatus;
  packet.extendedData[5] = status.powerStatus;
  return true;
}

bool Protocol::extractStatusData(const PdPacket &packet, StatusDataBlock &status)
{
  if (!isStatusMessage(packet) ||
      packet.extendedHeader.chunked ||
      packet.extendedHeader.requestChunk ||
      packet.extendedHeader.dataSize < 6 ||
      packet.extendedDataSize < 6)
  {
    return false;
  }

  status = {};
  status.valid = true;
  status.internalTemperaturePresent = packet.extendedData[0] != 0;
  status.internalTemperatureC = packet.extendedData[0];
  status.presentInput = packet.extendedData[1];
  status.presentBatteryInput = packet.extendedData[2];
  status.eventFlags = packet.extendedData[3];
  status.temperatureStatus = packet.extendedData[4];
  status.powerStatus = packet.extendedData[5];
  status.batteryStatusChangeEvent = (status.eventFlags & 0x80U) != 0;
  status.ocpEvent = (status.eventFlags & 0x40U) != 0;
  status.otpEvent = (status.eventFlags & 0x20U) != 0;
  status.operatingConditionChange = (status.eventFlags & 0x10U) != 0;
  status.sourceInputChange = (status.eventFlags & 0x08U) != 0;
  status.ovpEvent = (status.eventFlags & 0x04U) != 0;
  status.powerLimited = (status.powerStatus & 0x02U) != 0;
  status.sourceInputInvalid = (status.powerStatus & 0x04U) != 0;
  status.sourceInputCurrentLimitedByCable = (status.powerStatus & 0x08U) != 0;
  return true;
}

bool Protocol::buildPpsStatusData(PpsStatusDataBlock status, PdPacket &packet, const MessageHeader &header)
{
  packet = {};
  packet.header = header;
  packet.header.extended = true;
  packet.header.isDataMessage = true;
  packet.header.messageType = ExtPpsStatus;
  packet.extendedHeader.chunked = false;
  packet.extendedHeader.chunkNumber = 0;
  packet.extendedHeader.requestChunk = false;
  packet.extendedHeader.dataSize = 4;
  packet.extendedDataSize = 4;
  const auto voltageSteps = static_cast<uint16_t>(status.outputVoltageMv / 20U);
  packet.extendedData[0] = static_cast<uint8_t>(voltageSteps & 0xFFU);
  packet.extendedData[1] = static_cast<uint8_t>((voltageSteps >> 8) & 0xFFU);
  packet.extendedData[2] = static_cast<uint8_t>((status.outputCurrentMa / 50U) & 0xFFU);
  packet.extendedData[3] = status.rawFlags;
  return true;
}

bool Protocol::extractPpsStatusData(const PdPacket &packet, PpsStatusDataBlock &status)
{
  if (!isPpsStatusMessage(packet) ||
      packet.extendedHeader.chunked ||
      packet.extendedHeader.requestChunk ||
      packet.extendedHeader.dataSize < 4 ||
      packet.extendedDataSize < 4)
  {
    return false;
  }

  const auto voltageSteps = static_cast<uint16_t>(packet.extendedData[0] |
                                                  (static_cast<uint16_t>(packet.extendedData[1]) << 8));
  status = {};
  status.valid = true;
  status.outputVoltageMv = static_cast<uint16_t>(voltageSteps * 20U);
  status.outputCurrentMa = static_cast<uint16_t>(packet.extendedData[2] * 50U);
  status.rawFlags = packet.extendedData[3];
  status.operatingMode = static_cast<uint8_t>((status.rawFlags >> 6) & 0x03U);
  status.ptf = static_cast<uint8_t>((status.rawFlags >> 3) & 0x07U);
  status.currentLimited = (status.rawFlags & 0x04U) != 0;
  return true;
}

PacketType Protocol::decodePacketType(uint8_t token)
{
  switch (token & kRxTokenMask)
  {
  case kRxTokenSop:
    return PacketSop;
  case kRxTokenSopPrime:
    return PacketSopPrime;
  case kRxTokenSopDoublePrime:
    return PacketSopDoublePrime;
  case kRxTokenSopPrimeDebug:
    return PacketSopPrimeDebug;
  case kRxTokenSopDoublePrimeDebug:
    return PacketSopDoublePrimeDebug;
  default:
    return PacketUnknown;
  }
}

PacketType Protocol::targetToPacketType(PacketTarget target)
{
  switch (target)
  {
  case TargetSop:
    return PacketSop;
  case TargetSopPrime:
    return PacketSopPrime;
  case TargetSopDoublePrime:
    return PacketSopDoublePrime;
  }

  return PacketUnknown;
}

bool Protocol::isControlMessage(const PdPacket &packet)
{
  return packet.header.dataObjectCount == 0;
}

bool Protocol::isDataMessage(const PdPacket &packet)
{
  return packet.header.dataObjectCount != 0;
}

bool Protocol::isExtendedMessage(const PdPacket &packet)
{
  return packet.header.extended;
}

bool Protocol::isVendorDefinedMessage(const PdPacket &packet)
{
  return isDataMessage(packet) && dataType(packet) == DataVendorDefined;
}

bool Protocol::isStructuredVdmMessage(const PdPacket &packet)
{
  if (!isVendorDefinedMessage(packet) || packet.header.dataObjectCount == 0)
  {
    return false;
  }

  const auto header = packet.objects[0];
  return ((header >> 15) & 0x01U) != 0 && ((header >> 16) & 0xFFFFU) == kUsbPdSid;
}

bool Protocol::isSourceCapabilities(const PdPacket &packet)
{
  return isDataMessage(packet) && dataType(packet) == DataSourceCapabilities;
}

bool Protocol::isAlertMessage(const PdPacket &packet)
{
  return isDataMessage(packet) &&
         !isExtendedMessage(packet) &&
         dataType(packet) == DataAlert &&
         packet.header.dataObjectCount == 1;
}

bool Protocol::isStatusMessage(const PdPacket &packet)
{
  return isExtendedMessage(packet) && extendedType(packet) == ExtStatus;
}

bool Protocol::isPpsStatusMessage(const PdPacket &packet)
{
  return isExtendedMessage(packet) && extendedType(packet) == ExtPpsStatus;
}

bool Protocol::extractSourceCapabilities(const PdPacket &packet, SourceCapabilities &caps)
{
  if (!isSourceCapabilities(packet) || packet.header.dataObjectCount > kMaxObjects)
  {
    return false;
  }

  caps = {};
  caps.count = packet.header.dataObjectCount;

  for (uint8_t index = 0; index < caps.count; ++index)
  {
    caps.raw[index] = packet.objects[index];
  }

  return true;
}

bool Protocol::buildPayload(const PdPacket &packet, uint8_t *buffer, size_t bufferSize, size_t &payloadSize)
{
  if (buffer == nullptr)
  {
    return false;
  }

  PdPacket normalized = packet;
  if (packet.header.extended)
  {
    if (packet.extendedHeader.dataSize > kMaxExtendedDataSize ||
        packet.extendedDataSize < packet.extendedHeader.dataSize)
    {
      return false;
    }

    const auto extendedBytes = static_cast<size_t>(kExtendedHeaderSize + packet.extendedHeader.dataSize);
    normalized.header.dataObjectCount = static_cast<uint8_t>((extendedBytes + (kObjectSize - 1)) / kObjectSize);
  }
  else if (packet.header.dataObjectCount > kMaxObjects)
  {
    return false;
  }

  payloadSize = kHeaderSize + (static_cast<size_t>(normalized.header.dataObjectCount) * kObjectSize);
  if (bufferSize < payloadSize)
  {
    return false;
  }

  memset(buffer, 0, payloadSize);

  const auto header = encodeHeader(normalized.header);
  buffer[0] = static_cast<uint8_t>(header & 0xFFU);
  buffer[1] = static_cast<uint8_t>((header >> 8) & 0xFFU);

  if (normalized.header.extended)
  {
    const auto extendedHeader = encodeExtendedHeader(packet.extendedHeader);
    buffer[2] = static_cast<uint8_t>(extendedHeader & 0xFFU);
    buffer[3] = static_cast<uint8_t>((extendedHeader >> 8) & 0xFFU);
    memcpy(buffer + kHeaderSize + kExtendedHeaderSize, packet.extendedData, packet.extendedHeader.dataSize);
    return true;
  }

  for (uint8_t index = 0; index < normalized.header.dataObjectCount; ++index)
  {
    const auto object = normalized.objects[index];
    const auto offset = kHeaderSize + (static_cast<size_t>(index) * kObjectSize);
    buffer[offset + 0] = static_cast<uint8_t>(object & 0xFFU);
    buffer[offset + 1] = static_cast<uint8_t>((object >> 8) & 0xFFU);
    buffer[offset + 2] = static_cast<uint8_t>((object >> 16) & 0xFFU);
    buffer[offset + 3] = static_cast<uint8_t>((object >> 24) & 0xFFU);
  }

  return true;
}

bool Protocol::parsePayload(const uint8_t *payload, size_t payloadSize, PdPacket &packet)
{
  if (payload == nullptr || payloadSize < kHeaderSize)
  {
    return false;
  }

  const auto header = static_cast<uint16_t>(payload[0] | (static_cast<uint16_t>(payload[1]) << 8));
  packet.header = decodeHeader(header);

  const auto expectedSize = kHeaderSize + (static_cast<size_t>(packet.header.dataObjectCount) * kObjectSize);
  if (payloadSize < expectedSize || packet.header.dataObjectCount > kMaxObjects)
  {
    return false;
  }

  memset(packet.objects, 0, sizeof(packet.objects));
  memset(packet.extendedData, 0, sizeof(packet.extendedData));
  packet.extendedDataSize = 0;
  packet.extendedHeader = {};

  if (packet.header.extended)
  {
    if (packet.header.dataObjectCount == 0 || payloadSize < (kHeaderSize + kExtendedHeaderSize))
    {
      return false;
    }

    const auto rawExtendedHeader = static_cast<uint16_t>(payload[2] | (static_cast<uint16_t>(payload[3]) << 8));
    packet.extendedHeader = decodeExtendedHeader(rawExtendedHeader);
    if (packet.extendedHeader.dataSize > kMaxExtendedDataSize)
    {
      return false;
    }

    const auto availableData = payloadSize - kHeaderSize - kExtendedHeaderSize;
    packet.extendedDataSize = static_cast<uint8_t>(min(static_cast<size_t>(packet.extendedHeader.dataSize), availableData));
    if (packet.extendedDataSize != packet.extendedHeader.dataSize)
    {
      return false;
    }

    memcpy(packet.extendedData, payload + kHeaderSize + kExtendedHeaderSize, packet.extendedDataSize);
    return true;
  }

  for (uint8_t index = 0; index < packet.header.dataObjectCount; ++index)
  {
    const auto offset = kHeaderSize + (static_cast<size_t>(index) * kObjectSize);
    packet.objects[index] = static_cast<uint32_t>(payload[offset + 0]) |
                            (static_cast<uint32_t>(payload[offset + 1]) << 8) |
                            (static_cast<uint32_t>(payload[offset + 2]) << 16) |
                            (static_cast<uint32_t>(payload[offset + 3]) << 24);
  }

  return true;
}

bool Protocol::buildTxFrame(const PdPacket &packet,
                            PacketTarget target,
                            uint8_t *buffer,
                            size_t bufferSize,
                            size_t &frameSize,
                            bool appendTxOn)
{
  uint8_t payload[kMaxPayloadSize]{};
  size_t payloadSize = 0;
  if (!buildPayload(packet, payload, sizeof(payload), payloadSize))
  {
    return false;
  }

  frameSize = kSopTokenCount + 1 + payloadSize + kTrailerTokenCount + (appendTxOn ? 1 : 0);
  if (buffer == nullptr || bufferSize < frameSize)
  {
    return false;
  }

  size_t offset = 0;
  switch (target)
  {
  case TargetSop:
    buffer[offset++] = reg::kTokenSync1;
    buffer[offset++] = reg::kTokenSync1;
    buffer[offset++] = reg::kTokenSync1;
    buffer[offset++] = reg::kTokenSync2;
    break;
  case TargetSopPrime:
    buffer[offset++] = reg::kTokenSync1;
    buffer[offset++] = reg::kTokenSync1;
    buffer[offset++] = reg::kTokenSync3;
    buffer[offset++] = reg::kTokenSync3;
    break;
  case TargetSopDoublePrime:
    buffer[offset++] = reg::kTokenSync1;
    buffer[offset++] = reg::kTokenSync3;
    buffer[offset++] = reg::kTokenSync1;
    buffer[offset++] = reg::kTokenSync3;
    break;
  }
  buffer[offset++] = reg::packSymToken(static_cast<uint8_t>(payloadSize));

  memcpy(buffer + offset, payload, payloadSize);
  offset += payloadSize;

  buffer[offset++] = reg::kTokenJamCrc;
  buffer[offset++] = reg::kTokenEop;
  buffer[offset++] = reg::kTokenTxOff;
  if (appendTxOn)
  {
    buffer[offset++] = reg::kTokenTxOn;
  }

  frameSize = offset;
  return true;
}

bool Protocol::buildSopTxFrame(const PdPacket &packet, uint8_t *buffer, size_t bufferSize, size_t &frameSize, bool appendTxOn)
{
  return buildTxFrame(packet, TargetSop, buffer, bufferSize, frameSize, appendTxOn);
}

bool Protocol::transmit(const PdPacket &packet, PacketTarget target)
{
  TxResult ignored;
  return transmit(packet, target, ignored);
}

bool Protocol::transmit(const PdPacket &packet, PacketTarget target, TxResult &result)
{
  uint8_t frame[40]{};
  size_t frameSize = 0;
  result = {};
  result.payloadBuilt = true;
  const auto useTxOnToken = phy_.config().transmitStart == StartWithFifoToken;
  result.usedTxOnToken = useTxOnToken;
  result.frameBuilt = buildTxFrame(packet, target, frame, sizeof(frame), frameSize, useTxOnToken);
  result.frameSize = frameSize;
  if (!result.frameBuilt)
  {
    return false;
  }

  result.flushed = phy_.flushTxFifo();
  delayMicroseconds(250);
  result.prepared = result.flushed && phy_.prepareTransmit();
  result.written = result.prepared && phy_.writeTxFifo(frame, frameSize);
  result.started = result.written && (useTxOnToken || phy_.startTransmit());
  delayMicroseconds(250);
  result.debugRead = phy_.readDebugRegisters(result.after);
  result.ok = result.started;
  if (!result.ok)
  {
    return false;
  }

  return true;
}

bool Protocol::transmitSop(const PdPacket &packet)
{
  return transmit(packet, TargetSop);
}

bool Protocol::transmitSop(const PdPacket &packet, TxResult &result)
{
  return transmit(packet, TargetSop, result);
}

bool Protocol::receiveMessage(RxMessage &message)
{
  if (phy_.status().rxEmpty)
  {
    return false;
  }

  message = {};

  if (!phy_.readRxFifo(&message.rawToken, 1))
  {
    return false;
  }

  message.packetType = decodePacketType(message.rawToken);
  if (message.packetType == PacketUnknown)
  {
    return false;
  }

  uint8_t payload[kMaxPayloadSize]{};
  if (!phy_.readRxFifo(payload, kHeaderSize))
  {
    return false;
  }

  const auto rawHeader = static_cast<uint16_t>(payload[0] | (static_cast<uint16_t>(payload[1]) << 8));
  const auto header = decodeHeader(rawHeader);
  if (header.dataObjectCount > kMaxObjects)
  {
    return false;
  }

  const auto objectBytes = static_cast<size_t>(header.dataObjectCount) * kObjectSize;
  if (objectBytes != 0)
  {
    if (!phy_.readRxFifo(payload + kHeaderSize, objectBytes))
    {
      return false;
    }
  }

  const auto payloadSize = kHeaderSize + objectBytes;
  if (!parsePayload(payload, payloadSize, message.packet))
  {
    return false;
  }

  uint8_t crcBytes[kRxCrcSize]{};
  if (!phy_.readRxFifo(crcBytes, sizeof(crcBytes)))
  {
    return false;
  }

  message.crc = static_cast<uint32_t>(crcBytes[0]) |
                (static_cast<uint32_t>(crcBytes[1]) << 8) |
                (static_cast<uint32_t>(crcBytes[2]) << 16) |
                (static_cast<uint32_t>(crcBytes[3]) << 24);
  message.crcChecked = phy_.status().crcChecked;
  return true;
}
