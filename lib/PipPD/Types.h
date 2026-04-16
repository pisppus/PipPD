#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <optional>

enum Mode : uint8_t
{
  DualRole,
  Source,
  Sink,
};

enum CCLine : uint8_t
{
  None,
  CC1,
  CC2,
};

enum Current : uint8_t
{
  UnknownCurrent,
  NoCurrent,
  UsbDefault,
  Current1A5,
  Current3A0,
};

enum TransmitStart : uint8_t
{
  StartWithControl0,
  StartWithFifoToken,
};

enum SpecRevision : uint8_t
{
  Rev10 = 0,
  Rev20 = 1,
  Rev30 = 2,
};

struct DeviceId
{
  uint8_t raw = 0;
  uint8_t version = 0;
  uint8_t product = 0;
  uint8_t revision = 0;
};

struct Interrupts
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

struct ThresholdScan
{
  bool valid = false;
  bool alwaysLow = false;
  bool alwaysHigh = false;
  bool transitioned = false;
  uint8_t lastHighMdac = 0;
  uint8_t firstLowMdac = 0x3F;
};

struct Status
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
  uint8_t status0 = 0;
  uint8_t status1 = 0;
  uint8_t status1a = 0;
  uint8_t toggleCode = 0;
  Mode mode = Sink;
  std::optional<Mode> role{};
  CCLine cc = None;
  Current sinkCurrent = UnknownCurrent;
  uint8_t bcLevel = 0;
};

struct DebugRegisters
{
  uint8_t switches0 = 0;
  uint8_t switches1 = 0;
  uint8_t measure = 0;
  uint8_t control0 = 0;
  uint8_t control1 = 0;
  uint8_t control2 = 0;
  uint8_t control3 = 0;
  uint8_t power = 0;
  uint8_t status0a = 0;
  uint8_t status1a = 0;
  uint8_t status0 = 0;
  uint8_t status1 = 0;
};

struct Config
{
  TwoWire *wire = &Wire;
  uint8_t i2cAddress = 0x22;
  int8_t interruptPin = -1;
  Mode mode = Sink;
  SpecRevision specRevision = Rev30;
  Current sourceCurrent = UsbDefault;
  bool enableInternalPullDowns = true;
  bool enableVbusMonitoring = true;
  bool enableSopPrime = false;
  bool enableSopDoublePrime = false;
  bool enableAutoCrc = false;
  TransmitStart transmitStart = StartWithControl0;
};
