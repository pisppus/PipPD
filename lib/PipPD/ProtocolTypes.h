#pragma once

#include <Arduino.h>

enum SpecRevision : uint8_t
{
  Rev10 = 0,
  Rev20 = 1,
  Rev30 = 2,
};

enum ControlMessageType : uint8_t
{
  CtrlReserved = 0,
  CtrlGoodCrc = 1,
  CtrlGotoMin = 2,
  CtrlAccept = 3,
  CtrlReject = 4,
  CtrlPing = 5,
  CtrlPsRdy = 6,
  CtrlGetSourceCap = 7,
  CtrlGetSinkCap = 8,
  CtrlDrSwap = 9,
  CtrlPrSwap = 10,
  CtrlVconnSwap = 11,
  CtrlWait = 12,
  CtrlSoftReset = 13,
  CtrlDataReset = 14,
  CtrlDataResetComplete = 15,
  CtrlNotSupported = 16,
  CtrlGetSourceCapExtended = 17,
  CtrlGetStatus = 18,
  CtrlFrSwap = 19,
  CtrlGetPpsStatus = 20,
  CtrlGetCountryCodes = 21,
  CtrlGetSinkCapExtended = 22,
  CtrlGetSourceInfo = 23,
  CtrlGetRevision = 24,
};

enum DataMessageType : uint8_t
{
  DataSourceCapabilities = 1,
  DataRequest = 2,
  DataBist = 3,
  DataSinkCapabilities = 4,
  DataBatteryStatus = 5,
  DataAlert = 6,
  DataGetCountryInfo = 7,
  DataEnterUsb = 8,
  DataEprRequest = 9,
  DataEprMode = 10,
  DataSourceInfo = 11,
  DataRevision = 12,
};

enum PowerDataObjectType : uint8_t
{
  FixedSupply = 0,
  Battery = 1,
  VariableSupply = 2,
  Augmented = 3,
};

enum PacketType : uint8_t
{
  PacketUnknown = 0,
  PacketSop,
  PacketSopPrime,
  PacketSopDoublePrime,
  PacketSopPrimeDebug,
  PacketSopDoublePrimeDebug,
};

struct MessageHeader
{
  bool extended = false;
  uint8_t dataObjectCount = 0;
  uint8_t messageId = 0;
  bool powerRole = false;
  SpecRevision specRevision = Rev20;
  bool dataRole = false;
  uint8_t messageType = 0;
  bool isDataMessage = false;
};

struct PdPacket
{
  MessageHeader header{};
  uint32_t objects[7]{};
};

struct RxMessage
{
  PacketType packetType = PacketUnknown;
  PdPacket packet{};
  uint8_t rawToken = 0;
  uint32_t crc = 0;
  bool crcChecked = false;
};

struct SourceCapabilities
{
  uint32_t raw[7]{};
  uint8_t count = 0;
};

struct TxResult
{
  bool payloadBuilt = false;
  bool frameBuilt = false;
  bool flushed = false;
  bool prepared = false;
  bool written = false;
  bool started = false;
  bool debugRead = false;
  bool ok = false;
  bool usedTxOnToken = false;
  size_t frameSize = 0;
  DebugRegisters after{};
};

struct FixedSupplyPdo
{
  uint16_t voltageMv = 5000;
  uint16_t currentMa = 0;
  bool dualRolePower = false;
  bool usbSuspendSupported = false;
  bool unconstrainedPower = false;
  bool usbCommunicationsCapable = false;
  bool dualRoleData = false;
  bool unchunkedExtended = false;
};

struct ProgrammableSupplyPdo
{
  uint16_t minVoltageMv = 3300;
  uint16_t maxVoltageMv = 11000;
  uint16_t maxCurrentMa = 0;
  bool powerLimited = false;
};

struct FixedRequestDataObject
{
  uint8_t objectPosition = 1;
  uint16_t operatingCurrentMa = 0;
  uint16_t maximumCurrentMa = 0;
  bool capabilityMismatch = false;
  bool usbCommunicationsCapable = false;
  bool noUsbSuspend = true;
  bool unchunkedExtended = false;
};

struct PpsRequestDataObject
{
  uint8_t objectPosition = 1;
  uint16_t outputVoltageMv = 5000;
  uint16_t operatingCurrentMa = 0;
  bool capabilityMismatch = false;
  bool usbCommunicationsCapable = false;
  bool noUsbSuspend = true;
  bool unchunkedExtended = false;
};
