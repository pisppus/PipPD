#pragma once

#include <Arduino.h>
#include "PipPD.h"
#include "ProtocolTypes.h"

class Protocol
{
public:
  explicit Protocol(PipPD &phy) : phy_(phy) {}

  [[nodiscard]] static uint16_t encodeHeader(const MessageHeader &header);
  [[nodiscard]] static MessageHeader decodeHeader(uint16_t rawHeader);
  [[nodiscard]] static ControlMessageType controlType(const PdPacket &packet);
  [[nodiscard]] static DataMessageType dataType(const PdPacket &packet);
  [[nodiscard]] static PowerDataObjectType pdoType(uint32_t rawPdo);

  [[nodiscard]] static uint32_t makeFixedSourcePdo(const FixedSupplyPdo &pdo);
  [[nodiscard]] static FixedSupplyPdo parseFixedSourcePdo(uint32_t rawPdo);

  [[nodiscard]] static uint32_t makeProgrammableSupplyPdo(const ProgrammableSupplyPdo &pdo);
  [[nodiscard]] static ProgrammableSupplyPdo parseProgrammableSupplyPdo(uint32_t rawPdo);

  [[nodiscard]] static uint32_t makeFixedRequest(const FixedRequestDataObject &rdo);
  [[nodiscard]] static FixedRequestDataObject parseFixedRequest(uint32_t rawRdo);

  [[nodiscard]] static uint32_t makePpsRequest(const PpsRequestDataObject &rdo);
  [[nodiscard]] static PpsRequestDataObject parsePpsRequest(uint32_t rawRdo);

  [[nodiscard]] static PacketType decodePacketType(uint8_t token);
  [[nodiscard]] static bool isControlMessage(const PdPacket &packet);
  [[nodiscard]] static bool isDataMessage(const PdPacket &packet);
  [[nodiscard]] static bool isSourceCapabilities(const PdPacket &packet);
  [[nodiscard]] static bool extractSourceCapabilities(const PdPacket &packet, SourceCapabilities &caps);

  [[nodiscard]] static bool buildPayload(const PdPacket &packet, uint8_t *buffer, size_t bufferSize, size_t &payloadSize);
  [[nodiscard]] static bool parsePayload(const uint8_t *payload, size_t payloadSize, PdPacket &packet);
  [[nodiscard]] static bool buildSopTxFrame(const PdPacket &packet, uint8_t *buffer, size_t bufferSize, size_t &frameSize, bool appendTxOn = false);

  [[nodiscard]] bool transmitSop(const PdPacket &packet);
  [[nodiscard]] bool transmitSop(const PdPacket &packet, TxResult &result);
  [[nodiscard]] bool receiveMessage(RxMessage &message);

private:
  PipPD &phy_;
};
