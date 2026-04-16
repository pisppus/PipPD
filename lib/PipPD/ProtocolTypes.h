#pragma once

#include <Arduino.h>
#include "Types.h"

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
  DataVendorDefined = 15,
};

enum ExtendedMessageType : uint8_t
{
  ExtReserved = 0,
  ExtSourceCapabilitiesExtended = 1,
  ExtStatus = 2,
  ExtGetBatteryCapabilities = 3,
  ExtGetBatteryStatus = 4,
  ExtBatteryCapabilities = 5,
  ExtGetManufacturerInfo = 6,
  ExtManufacturerInfo = 7,
  ExtSecurityRequest = 8,
  ExtSecurityResponse = 9,
  ExtFirmwareUpdateRequest = 10,
  ExtFirmwareUpdateResponse = 11,
  ExtPpsStatus = 12,
  ExtCountryInfo = 13,
  ExtCountryCodes = 14,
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

enum PacketTarget : uint8_t
{
  TargetSop = 0,
  TargetSopPrime,
  TargetSopDoublePrime,
};

enum StructuredVdmVersion : uint8_t
{
  StructuredVdmVersion10 = 0,
  StructuredVdmVersion20 = 1,
};

enum StructuredVdmCommandType : uint8_t
{
  StructuredVdmRequest = 0,
  StructuredVdmAck = 1,
  StructuredVdmNak = 2,
  StructuredVdmBusy = 3,
};

enum StructuredVdmCommand : uint8_t
{
  VdmDiscoverIdentity = 1,
};

enum CableProductType : uint8_t
{
  CableProductTypeUnknown = 0,
  CableProductTypePassive = 3,
  CableProductTypeActive = 4,
  CableProductTypeVpd = 6,
};

enum CableCurrentCapability : uint8_t
{
  CableCurrentDefault = 0,
  CableCurrent3A = 1,
  CableCurrent5A = 2,
  CableCurrentReserved = 3,
};

enum CableUsbSpeed : uint8_t
{
  CableUsb2Only = 0,
  CableUsb32Gen1 = 1,
  CableUsb32Gen2 = 2,
  CableUsb4Gen3 = 3,
  CableUsbSpeedReserved4 = 4,
  CableUsbSpeedReserved5 = 5,
  CableUsbSpeedReserved6 = 6,
  CableUsbSpeedReserved7 = 7,
};

struct StructuredVdmHeader
{
  uint16_t vendorId = 0xFF00;
  StructuredVdmVersion version = StructuredVdmVersion10;
  uint8_t objectPosition = 0;
  StructuredVdmCommandType commandType = StructuredVdmRequest;
  StructuredVdmCommand command = VdmDiscoverIdentity;
};

struct IdHeaderVdo
{
  uint16_t vendorId = 0;
  CableProductType productType = CableProductTypeUnknown;
  bool usbHostCapable = false;
  bool usbDeviceCapable = false;
  bool modalOperationSupported = false;
};

struct CertStatVdo
{
  uint32_t xid = 0;
};

struct ProductVdo
{
  uint16_t productId = 0;
  uint16_t bcdDevice = 0;
};

struct CableVdo
{
  uint8_t hardwareVersion = 0;
  uint8_t firmwareVersion = 0;
  uint8_t cableLatency = 0;
  uint8_t terminationType = 0;
  uint8_t maximumVbusVoltage = 0;
  CableCurrentCapability currentCapability = CableCurrentDefault;
  CableUsbSpeed usbSpeed = CableUsb2Only;
  bool sopDoublePrimeControllerPresent = false;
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

struct ExtendedHeader
{
  bool chunked = false;
  uint8_t chunkNumber = 0;
  bool requestChunk = false;
  uint16_t dataSize = 0;
};

struct PdPacket
{
  MessageHeader header{};
  ExtendedHeader extendedHeader{};
  uint8_t extendedData[26]{};
  uint8_t extendedDataSize = 0;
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

struct AlertDataObject
{
  uint8_t fixedBatteriesChanged = 0;
  uint8_t hotSwappableBatteriesChanged = 0;
  bool batteryStatusChangeEvent = false;
  bool ocpEvent = false;
  bool otpEvent = false;
  bool operatingConditionChange = false;
  bool sourceInputChange = false;
  bool ovpEvent = false;
};

struct StatusDataBlock
{
  bool valid = false;
  bool internalTemperaturePresent = false;
  uint8_t internalTemperatureC = 0;
  uint8_t presentInput = 0;
  uint8_t presentBatteryInput = 0;
  uint8_t eventFlags = 0;
  uint8_t temperatureStatus = 0;
  uint8_t powerStatus = 0;
  bool batteryStatusChangeEvent = false;
  bool ocpEvent = false;
  bool otpEvent = false;
  bool operatingConditionChange = false;
  bool sourceInputChange = false;
  bool ovpEvent = false;
  bool powerLimited = false;
  bool sourceInputInvalid = false;
  bool sourceInputCurrentLimitedByCable = false;
};

struct PpsStatusDataBlock
{
  bool valid = false;
  uint16_t outputVoltageMv = 0;
  uint16_t outputCurrentMa = 0;
  uint8_t rawFlags = 0;
  uint8_t operatingMode = 0;
  uint8_t ptf = 0;
  bool currentLimited = false;
};
