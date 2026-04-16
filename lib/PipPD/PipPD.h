#pragma once

#include <Arduino.h>
#include "Types.h"

class PipPD
{
public:
  [[nodiscard]] bool begin(const Config &config = {});
  [[nodiscard]] bool reset();
  [[nodiscard]] bool update();

  [[nodiscard]] bool restartDetection();
  [[nodiscard]] bool stopDetection();
  [[nodiscard]] bool setMode(Mode mode);
  [[nodiscard]] bool setSpecRevision(SpecRevision revision);
  [[nodiscard]] bool setSourceCurrent(Current current);

  [[nodiscard]] bool readInterrupts(Interrupts &interrupts);
  [[nodiscard]] bool clearInterrupts();

  [[nodiscard]] bool flushRxFifo();
  [[nodiscard]] bool flushTxFifo();
  [[nodiscard]] bool enableAutoCrc(bool enabled = true);
  [[nodiscard]] bool enableSopPrime(bool enabled = true);
  [[nodiscard]] bool enableSopDoublePrime(bool enabled = true);
  [[nodiscard]] bool sendHardReset();
  [[nodiscard]] bool prepareTransmit();
  [[nodiscard]] bool writeTxFifo(const uint8_t *data, size_t size);
  [[nodiscard]] bool readRxFifo(uint8_t *data, size_t size);
  [[nodiscard]] bool startTransmit();

  [[nodiscard]] bool measureCC(CCLine line, uint8_t mdac, bool &levelHigh);
  [[nodiscard]] bool measureVBUS(uint8_t mdac, bool &levelHigh);
  [[nodiscard]] bool scanCC(CCLine line, ThresholdScan &scan, uint8_t maxMdac = 63);
  [[nodiscard]] bool scanVBUS(ThresholdScan &scan, uint8_t maxMdac = 63);
  [[nodiscard]] bool readDebugRegisters(DebugRegisters &debug);

  [[nodiscard]] bool online() const { return online_; }
  [[nodiscard]] bool attached() const { return status_.attached; }
  [[nodiscard]] bool hasInterrupt() const;
  [[nodiscard]] bool vbusPresent() const { return status_.vbusOk; }

  [[nodiscard]] Mode mode() const { return status_.mode; }
  [[nodiscard]] std::optional<Mode> role() const { return status_.role; }
  [[nodiscard]] CCLine orientation() const { return status_.cc; }
  [[nodiscard]] Current sinkCurrent() const { return status_.sinkCurrent; }

  [[nodiscard]] const Config &config() const { return config_; }
  [[nodiscard]] const DeviceId &deviceId() const { return deviceId_; }
  [[nodiscard]] const Status &status() const { return status_; }
  [[nodiscard]] const Interrupts &lastInterrupts() const { return interrupts_; }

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

  [[nodiscard]] bool readRegister(uint8_t reg, uint8_t &value);
  [[nodiscard]] bool writeRegister(uint8_t reg, uint8_t value);
  [[nodiscard]] bool writeRegisters(uint8_t reg, const uint8_t *data, size_t size);
  [[nodiscard]] bool readRegisters(uint8_t reg, uint8_t *data, size_t size);

  [[nodiscard]] bool readDeviceIdInternal();
  [[nodiscard]] bool initializeChip();
  [[nodiscard]] bool configurePdEngine();
  [[nodiscard]] bool applyMode(Mode mode);
  [[nodiscard]] bool applyControl0(bool txStart = false, bool txFlush = false);
  [[nodiscard]] bool applyPdOptions();
  [[nodiscard]] bool configureDetectionPath(CCLine line);
  [[nodiscard]] bool configureTransmitPath();
  [[nodiscard]] bool refreshStatus();
  [[nodiscard]] bool updateAttachState(uint8_t status0, uint8_t status1, uint8_t status1a);
  [[nodiscard]] bool updateSinkCurrent();
  [[nodiscard]] bool sampleInterrupts(Interrupts &interrupts);
  [[nodiscard]] bool sampleComparator(bool &levelHigh);
  [[nodiscard]] bool restoreMeasurementState(uint8_t switches0, uint8_t measure);
  [[nodiscard]] bool runThresholdScan(bool isVbus, CCLine line, ThresholdScan &scan, uint8_t maxMdac);

  [[nodiscard]] static constexpr uint8_t encodeMode(Mode mode)
  {
    switch (mode)
    {
    case DualRole:
      return 0x01;
    case Sink:
      return 0x02;
    case Source:
      return 0x03;
    }
    return 0x01;
  }

  [[nodiscard]] static constexpr uint8_t encodeCurrent(Current current)
  {
    switch (current)
    {
    case NoCurrent:
      return 0x00;
    case UsbDefault:
      return 0x01;
    case Current1A5:
      return 0x02;
    case Current3A0:
      return 0x03;
    case UnknownCurrent:
      return 0x00;
    }
    return 0x01;
  }

  [[nodiscard]] static constexpr Current decodeCurrent(uint8_t bcLevel)
  {
    switch (bcLevel & 0x03)
    {
    case 0x00:
      return NoCurrent;
    case 0x01:
      return UsbDefault;
    case 0x02:
      return Current1A5;
    case 0x03:
      return Current3A0;
    }
    return UnknownCurrent;
  }

  [[nodiscard]] static ToggleResult decodeToggleResult(uint8_t status1a);
  [[nodiscard]] static Interrupts decodeInterrupts(uint8_t main, uint8_t a, uint8_t b);

  Config config_{};
  DeviceId deviceId_{};
  Status status_{};
  Interrupts interrupts_{};
  bool online_ = false;
  bool communicationMode_ = false;
};
