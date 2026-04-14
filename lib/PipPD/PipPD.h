#pragma once

#include <Arduino.h>
#include "Types.h"

class PipPD
{
public:
  PipPD() = default;

  bool begin(const PipPDConfig &config = PipPDConfig{});
  bool reset();
  bool update();

  bool restartDetection();
  bool stopDetection();
  bool setMode(PipPDMode mode);
  bool setSourceCurrent(PipPDSourceCurrent current);

  bool readInterrupts(PipPDInterrupts &interrupts);
  bool clearInterrupts();

  bool flushRxFifo();
  bool flushTxFifo();
  bool enableAutoCrc(bool enabled = true);
  bool sendHardReset();
  bool writeTxFifo(const uint8_t *data, size_t size);
  bool readRxFifo(uint8_t *data, size_t size);
  bool startTransmit();

  bool measureCC(PipPDCCLine line, uint8_t mdac, bool &levelHigh);
  bool measureVBUS(uint8_t mdac, bool &levelHigh);

  bool online() const { return online_; }
  bool attached() const { return status_.attached; }
  bool hasInterrupt() const;
  bool vbusPresent() const { return status_.vbusOk; }

  PipPDMode mode() const { return status_.mode; }
  PipPDPowerRole powerRole() const { return status_.role; }
  PipPDCCLine orientation() const { return status_.cc; }
  PipPDSinkCurrent sinkCurrent() const { return status_.sinkCurrent; }

  const PipPDConfig &config() const { return config_; }
  const PipPDDeviceId &deviceId() const { return deviceId_; }
  const PipPDStatus &status() const { return status_; }
  const PipPDInterrupts &lastInterrupts() const { return interrupts_; }

private:
  enum class ToggleResult : uint8_t
  {
    Running = 0,
    SourceCC1 = 1,
    SourceCC2 = 2,
    SinkCC1 = 5,
    SinkCC2 = 6,
    AudioAccessory = 7,
    Unknown = 0xFF,
  };

  bool readRegister(uint8_t reg, uint8_t &value);
  bool writeRegister(uint8_t reg, uint8_t value);
  bool writeRegisters(uint8_t reg, const uint8_t *data, size_t size);
  bool readRegisters(uint8_t reg, uint8_t *data, size_t size);

  bool readDeviceIdInternal();
  bool initializeChip();
  bool applyMode(PipPDMode mode);
  bool applyControl0(bool txStart = false, bool txFlush = false);
  bool applyPdOptions();
  bool configureDetectionPath(PipPDCCLine line);
  bool configureTransmitPath();
  bool refreshStatus();
  bool updateAttachState(uint8_t status0, uint8_t status1, uint8_t status1a);
  bool updateSinkCurrent();
  bool sampleInterrupts(PipPDInterrupts &interrupts);
  bool sampleComparator(bool &levelHigh);
  bool restoreMeasurementState(uint8_t switches0, uint8_t measure);

  static uint8_t encodeMode(PipPDMode mode);
  static uint8_t encodeSourceCurrent(PipPDSourceCurrent current);
  static PipPDSinkCurrent decodeSinkCurrent(uint8_t bcLevel);
  static ToggleResult decodeToggleResult(uint8_t status1a);
  static PipPDInterrupts decodeInterrupts(uint8_t main, uint8_t a, uint8_t b);

  PipPDConfig config_{};
  PipPDDeviceId deviceId_{};
  PipPDStatus status_{};
  PipPDInterrupts interrupts_{};
  bool online_ = false;
};

using FUSB302 = PipPD;
