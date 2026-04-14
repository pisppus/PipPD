#pragma once

#include <Arduino.h>
#include <Wire.h>

enum class PipPDMode : uint8_t
{
  DualRole,
  Source,
  Sink,
};

enum class PipPDPowerRole : uint8_t
{
  Unknown,
  Source,
  Sink,
};

enum class PipPDCCLine : uint8_t
{
  None,
  CC1,
  CC2,
};

enum class PipPDSourceCurrent : uint8_t
{
  None,
  UsbDefault,
  TypeC1_5A,
  TypeC3_0A,
};

enum class PipPDSinkCurrent : uint8_t
{
  Unknown,
  None,
  UsbDefault,
  TypeC1_5A,
  TypeC3_0A,
};

struct PipPDDeviceId
{
  uint8_t raw = 0;
  uint8_t version = 0;
  uint8_t product = 0;
  uint8_t revision = 0;
};

struct PipPDInterrupts
{
  uint8_t main = 0;
  uint8_t a = 0;
  uint8_t b = 0;

  bool vbusOk = false;
  bool activity = false;
  bool compChanged = false;
  bool crcChecked = false;
  bool alert = false;
  bool wake = false;
  bool collision = false;
  bool bcLevelChanged = false;

  bool ocpOrTemp = false;
  bool toggleDone = false;
  bool softFail = false;
  bool retryFail = false;
  bool hardResetSent = false;
  bool txSent = false;
  bool softResetReceived = false;
  bool hardResetReceived = false;
  bool goodCrcSent = false;
};

struct PipPDStatus
{
  bool attached = false;
  bool toggleRunning = false;
  bool audioAccessory = false;
  bool vbusOk = false;
  bool activity = false;
  bool comparatorHigh = false;
  bool crcChecked = false;
  bool alert = false;
  bool wake = false;
  bool rxEmpty = true;
  bool rxFull = false;
  bool txEmpty = true;
  bool txFull = false;
  bool overCurrent = false;
  bool overTemperature = false;
  PipPDMode mode = PipPDMode::DualRole;
  PipPDPowerRole role = PipPDPowerRole::Unknown;
  PipPDCCLine cc = PipPDCCLine::None;
  PipPDSinkCurrent sinkCurrent = PipPDSinkCurrent::Unknown;
  uint8_t bcLevel = 0;
};

struct PipPDConfig
{
  TwoWire *wire = &Wire;
  uint8_t i2cAddress = 0x22;
  int8_t interruptPin = -1;
  PipPDMode mode = PipPDMode::Sink;
  PipPDSourceCurrent sourceCurrent = PipPDSourceCurrent::UsbDefault;
  bool enableVbusMonitoring = true;
  bool enableSopPrime = false;
  bool enableSopDoublePrime = false;
  bool enableAutoCrc = false;
};

using FUSB302Mode = PipPDMode;
using FUSB302PowerRole = PipPDPowerRole;
using FUSB302CCLine = PipPDCCLine;
using FUSB302SourceCurrent = PipPDSourceCurrent;
using FUSB302SinkCurrent = PipPDSinkCurrent;
using FUSB302DeviceId = PipPDDeviceId;
using FUSB302Interrupts = PipPDInterrupts;
using FUSB302Status = PipPDStatus;
using FUSB302Config = PipPDConfig;
