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
  [[nodiscard]] static uint16_t encodeExtendedHeader(const ExtendedHeader &header);
  [[nodiscard]] static ExtendedHeader decodeExtendedHeader(uint16_t rawHeader);
  [[nodiscard]] static ControlMessageType controlType(const PdPacket &packet);
  [[nodiscard]] static DataMessageType dataType(const PdPacket &packet);
  [[nodiscard]] static ExtendedMessageType extendedType(const PdPacket &packet);
  [[nodiscard]] static PowerDataObjectType pdoType(uint32_t rawPdo);
  [[nodiscard]] static uint32_t makeStructuredVdmHeader(const StructuredVdmHeader &header);
  [[nodiscard]] static StructuredVdmHeader parseStructuredVdmHeader(uint32_t rawHeader);
  [[nodiscard]] static IdHeaderVdo parseIdHeaderVdo(uint32_t rawVdo);
  [[nodiscard]] static CertStatVdo parseCertStatVdo(uint32_t rawVdo);
  [[nodiscard]] static ProductVdo parseProductVdo(uint32_t rawVdo);
  [[nodiscard]] static CableVdo parseCableVdo(uint32_t rawVdo, CableProductType productType);

  [[nodiscard]] static uint32_t makeFixedSourcePdo(const FixedSupplyPdo &pdo);
  [[nodiscard]] static FixedSupplyPdo parseFixedSourcePdo(uint32_t rawPdo);

  [[nodiscard]] static uint32_t makeProgrammableSupplyPdo(const ProgrammableSupplyPdo &pdo);
  [[nodiscard]] static ProgrammableSupplyPdo parseProgrammableSupplyPdo(uint32_t rawPdo);

  [[nodiscard]] static uint32_t makeFixedRequest(const FixedRequestDataObject &rdo);
  [[nodiscard]] static FixedRequestDataObject parseFixedRequest(uint32_t rawRdo);

  [[nodiscard]] static uint32_t makePpsRequest(const PpsRequestDataObject &rdo);
  [[nodiscard]] static PpsRequestDataObject parsePpsRequest(uint32_t rawRdo);
  [[nodiscard]] static uint32_t makeAlertDataObject(const AlertDataObject &alert);
  [[nodiscard]] static AlertDataObject parseAlertDataObject(uint32_t rawAdo);
  [[nodiscard]] static bool buildStatusData(StatusDataBlock status, PdPacket &packet, const MessageHeader &header);
  [[nodiscard]] static bool extractStatusData(const PdPacket &packet, StatusDataBlock &status);
  [[nodiscard]] static bool buildPpsStatusData(PpsStatusDataBlock status, PdPacket &packet, const MessageHeader &header);
  [[nodiscard]] static bool extractPpsStatusData(const PdPacket &packet, PpsStatusDataBlock &status);

  [[nodiscard]] static PacketType decodePacketType(uint8_t token);
  [[nodiscard]] static PacketType targetToPacketType(PacketTarget target);
  [[nodiscard]] static bool isControlMessage(const PdPacket &packet);
  [[nodiscard]] static bool isDataMessage(const PdPacket &packet);
  [[nodiscard]] static bool isExtendedMessage(const PdPacket &packet);
  [[nodiscard]] static bool isVendorDefinedMessage(const PdPacket &packet);
  [[nodiscard]] static bool isStructuredVdmMessage(const PdPacket &packet);
  [[nodiscard]] static bool isSourceCapabilities(const PdPacket &packet);
  [[nodiscard]] static bool isAlertMessage(const PdPacket &packet);
  [[nodiscard]] static bool isStatusMessage(const PdPacket &packet);
  [[nodiscard]] static bool isPpsStatusMessage(const PdPacket &packet);
  [[nodiscard]] static bool extractSourceCapabilities(const PdPacket &packet, SourceCapabilities &caps);

  [[nodiscard]] static bool buildPayload(const PdPacket &packet, uint8_t *buffer, size_t bufferSize, size_t &payloadSize);
  [[nodiscard]] static bool parsePayload(const uint8_t *payload, size_t payloadSize, PdPacket &packet);
  [[nodiscard]] static bool buildTxFrame(const PdPacket &packet,
                                         PacketTarget target,
                                         uint8_t *buffer,
                                         size_t bufferSize,
                                         size_t &frameSize,
                                         bool appendTxOn = false);
  [[nodiscard]] static bool buildSopTxFrame(const PdPacket &packet, uint8_t *buffer, size_t bufferSize, size_t &frameSize, bool appendTxOn = false);

  [[nodiscard]] bool transmit(const PdPacket &packet, PacketTarget target);
  [[nodiscard]] bool transmit(const PdPacket &packet, PacketTarget target, TxResult &result);
  [[nodiscard]] bool transmitSop(const PdPacket &packet);
  [[nodiscard]] bool transmitSop(const PdPacket &packet, TxResult &result);
  [[nodiscard]] bool receiveMessage(RxMessage &message);

private:
  PipPD &phy_;
};
