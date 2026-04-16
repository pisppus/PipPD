#include "Protocol.h"
#include "Registers.h"

namespace
{

  using namespace pippd_detail;

  constexpr size_t kHeaderSize = 2;
  constexpr size_t kObjectSize = 4;
  constexpr size_t kMaxObjects = 7;
  constexpr size_t kMaxPayloadSize = kHeaderSize + (kMaxObjects * kObjectSize);
  constexpr size_t kSopTokenCount = 4;
  constexpr size_t kTrailerTokenCount = 2;
  constexpr size_t kRxCrcSize = 4;
  constexpr uint8_t kRxTokenMask = 0xE0;
  constexpr uint8_t kRxTokenSop = 0xE0;
  constexpr uint8_t kRxTokenSopPrime = 0xC0;
  constexpr uint8_t kRxTokenSopDoublePrime = 0xA0;
  constexpr uint8_t kRxTokenSopPrimeDebug = 0x80;
  constexpr uint8_t kRxTokenSopDoublePrimeDebug = 0x60;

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

ControlMessageType Protocol::controlType(const PdPacket &packet)
{
  return static_cast<ControlMessageType>(packet.header.messageType);
}

DataMessageType Protocol::dataType(const PdPacket &packet)
{
  return static_cast<DataMessageType>(packet.header.messageType);
}

PowerDataObjectType Protocol::pdoType(uint32_t rawPdo)
{
  return static_cast<PowerDataObjectType>((rawPdo >> 30) & 0x03U);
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

bool Protocol::isControlMessage(const PdPacket &packet)
{
  return packet.header.dataObjectCount == 0;
}

bool Protocol::isDataMessage(const PdPacket &packet)
{
  return packet.header.dataObjectCount != 0;
}

bool Protocol::isSourceCapabilities(const PdPacket &packet)
{
  return isDataMessage(packet) && dataType(packet) == DataSourceCapabilities;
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
  if (buffer == nullptr || packet.header.dataObjectCount > kMaxObjects)
  {
    return false;
  }

  payloadSize = kHeaderSize + (static_cast<size_t>(packet.header.dataObjectCount) * kObjectSize);
  if (bufferSize < payloadSize)
  {
    return false;
  }

  const auto header = encodeHeader(packet.header);
  buffer[0] = static_cast<uint8_t>(header & 0xFFU);
  buffer[1] = static_cast<uint8_t>((header >> 8) & 0xFFU);

  for (uint8_t index = 0; index < packet.header.dataObjectCount; ++index)
  {
    const auto object = packet.objects[index];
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

bool Protocol::buildSopTxFrame(const PdPacket &packet, uint8_t *buffer, size_t bufferSize, size_t &frameSize, bool appendTxOn)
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
  buffer[offset++] = reg::kTokenSync1;
  buffer[offset++] = reg::kTokenSync1;
  buffer[offset++] = reg::kTokenSync1;
  buffer[offset++] = reg::kTokenSync2;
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

bool Protocol::transmitSop(const PdPacket &packet)
{
  TxResult ignored;
  return transmitSop(packet, ignored);
}

bool Protocol::transmitSop(const PdPacket &packet, TxResult &result)
{
  uint8_t frame[40]{};
  size_t frameSize = 0;
  result = {};
  result.payloadBuilt = true;
  const auto useTxOnToken = phy_.config().transmitStart == StartWithFifoToken;
  result.usedTxOnToken = useTxOnToken;
  result.frameBuilt = buildSopTxFrame(packet, frame, sizeof(frame), frameSize, useTxOnToken);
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
