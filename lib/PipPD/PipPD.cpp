#include "PipPD.h"
#include "Registers.h"

namespace
{

  using namespace pippd_detail;

  constexpr uint8_t kMeasureMdacOpen = 0x00;

}

bool PipPD::begin(const PipPDConfig &config)
{
  config_ = config;
  deviceId_ = PipPDDeviceId{};
  status_ = PipPDStatus{};
  interrupts_ = PipPDInterrupts{};
  online_ = false;

  if (config_.wire == nullptr)
  {
    return false;
  }

  if (config_.interruptPin >= 0)
  {
    pinMode(config_.interruptPin, INPUT_PULLUP);
  }

  if (!readDeviceIdInternal())
  {
    return false;
  }

  if (!initializeChip())
  {
    return false;
  }

  online_ = true;
  return true;
}

bool PipPD::reset()
{
  if (!writeRegister(reg::kReset, reg::kResetSwRes))
  {
    return false;
  }

  delay(5);
  return initializeChip();
}

bool PipPD::update()
{
  if (!online_)
  {
    return false;
  }

  return refreshStatus();
}

bool PipPD::restartDetection()
{
  return applyMode(config_.mode);
}

bool PipPD::stopDetection()
{
  if (!writeRegister(reg::kControl2, 0x00))
  {
    return false;
  }

  if (!writeRegister(reg::kSwitches0, 0x00))
  {
    return false;
  }

  status_.attached = false;
  status_.toggleRunning = false;
  status_.role = PipPDPowerRole::Unknown;
  status_.cc = PipPDCCLine::None;
  status_.sinkCurrent = PipPDSinkCurrent::Unknown;
  return true;
}

bool PipPD::setMode(PipPDMode mode)
{
  config_.mode = mode;
  return applyMode(mode);
}

bool PipPD::setSourceCurrent(PipPDSourceCurrent current)
{
  config_.sourceCurrent = current;
  return applyControl0();
}

bool PipPD::readInterrupts(PipPDInterrupts &interrupts)
{
  if (!online_)
  {
    return false;
  }

  if (!sampleInterrupts(interrupts))
  {
    return false;
  }

  interrupts_ = interrupts;
  return true;
}

bool PipPD::clearInterrupts()
{
  PipPDInterrupts ignored;
  return sampleInterrupts(ignored);
}

bool PipPD::flushRxFifo()
{
  return writeRegister(reg::kControl1, reg::kControl1RxFlush) && applyPdOptions();
}

bool PipPD::flushTxFifo()
{
  return applyControl0(false, true);
}

bool PipPD::enableAutoCrc(bool enabled)
{
  config_.enableAutoCrc = enabled;
  return applyPdOptions();
}

bool PipPD::sendHardReset()
{
  if (!configureTransmitPath())
  {
    return false;
  }

  return writeRegister(reg::kControl3, reg::kControl3SendHardReset);
}

bool PipPD::writeTxFifo(const uint8_t *data, size_t size)
{
  if (data == nullptr || size == 0 || size > 32)
  {
    return false;
  }

  return writeRegisters(reg::kFifo, data, size);
}

bool PipPD::readRxFifo(uint8_t *data, size_t size)
{
  if (data == nullptr || size == 0)
  {
    return false;
  }

  return readRegisters(reg::kFifo, data, size);
}

bool PipPD::startTransmit()
{
  if (!configureTransmitPath())
  {
    return false;
  }

  return applyControl0(true, false);
}

bool PipPD::measureCC(PipPDCCLine line, uint8_t mdac, bool &levelHigh)
{
  if (line == PipPDCCLine::None)
  {
    return false;
  }

  uint8_t oldSwitches0 = 0;
  uint8_t oldMeasure = 0;
  if (!readRegister(reg::kSwitches0, oldSwitches0) ||
      !readRegister(reg::kMeasure, oldMeasure))
  {
    return false;
  }

  const uint8_t switches0 = (line == PipPDCCLine::CC1) ? reg::kSwitches0MeasureCc1 : reg::kSwitches0MeasureCc2;
  const uint8_t measure = static_cast<uint8_t>(mdac & reg::kMeasureMdacMask);
  if (!writeRegister(reg::kSwitches0, switches0) ||
      !writeRegister(reg::kMeasure, measure))
  {
    return false;
  }

  delayMicroseconds(50);
  const bool ok = sampleComparator(levelHigh);
  return restoreMeasurementState(oldSwitches0, oldMeasure) && ok;
}

bool PipPD::measureVBUS(uint8_t mdac, bool &levelHigh)
{
  uint8_t oldSwitches0 = 0;
  uint8_t oldMeasure = 0;
  if (!readRegister(reg::kSwitches0, oldSwitches0) ||
      !readRegister(reg::kMeasure, oldMeasure))
  {
    return false;
  }

  const uint8_t measure = static_cast<uint8_t>(reg::kMeasureVbus | (mdac & reg::kMeasureMdacMask));
  if (!writeRegister(reg::kSwitches0, 0x00) ||
      !writeRegister(reg::kMeasure, measure))
  {
    return false;
  }

  delayMicroseconds(50);
  const bool ok = sampleComparator(levelHigh);
  return restoreMeasurementState(oldSwitches0, oldMeasure) && ok;
}

bool PipPD::hasInterrupt() const
{
  if (config_.interruptPin < 0)
  {
    return false;
  }

  return digitalRead(config_.interruptPin) == LOW;
}

bool PipPD::readRegister(uint8_t regAddress, uint8_t &value)
{
  return readRegisters(regAddress, &value, 1);
}

bool PipPD::writeRegister(uint8_t regAddress, uint8_t value)
{
  return writeRegisters(regAddress, &value, 1);
}

bool PipPD::writeRegisters(uint8_t regAddress, const uint8_t *data, size_t size)
{
  config_.wire->beginTransmission(config_.i2cAddress);
  config_.wire->write(regAddress);
  if (size > 0)
  {
    config_.wire->write(data, size);
  }
  return config_.wire->endTransmission() == 0;
}

bool PipPD::readRegisters(uint8_t regAddress, uint8_t *data, size_t size)
{
  config_.wire->beginTransmission(config_.i2cAddress);
  config_.wire->write(regAddress);
  if (config_.wire->endTransmission(false) != 0)
  {
    return false;
  }

  if (config_.wire->requestFrom(static_cast<int>(config_.i2cAddress), static_cast<int>(size)) != static_cast<int>(size))
  {
    return false;
  }

  for (size_t index = 0; index < size; ++index)
  {
    data[index] = config_.wire->read();
  }

  return true;
}

bool PipPD::readDeviceIdInternal()
{
  uint8_t raw = 0;
  if (!readRegister(reg::kDeviceId, raw))
  {
    return false;
  }

  deviceId_.raw = raw;
  deviceId_.version = (raw >> 4) & 0x0F;
  deviceId_.product = (raw >> 2) & 0x03;
  deviceId_.revision = raw & 0x03;
  return true;
}

bool PipPD::initializeChip()
{
  if (!readDeviceIdInternal())
  {
    return false;
  }

  if (!writeRegister(reg::kPower, reg::kPowerToggle))
  {
    return false;
  }

  if (!writeRegister(reg::kMask, 0x00) ||
      !writeRegister(reg::kMaskA, 0x00) ||
      !writeRegister(reg::kMaskB, 0x00))
  {
    return false;
  }

  if (!flushRxFifo())
  {
    return false;
  }

  if (!applyPdOptions())
  {
    return false;
  }

  if (!applyMode(config_.mode))
  {
    return false;
  }

  return refreshStatus();
}

bool PipPD::applyMode(PipPDMode mode)
{
  if (!applyControl0())
  {
    return false;
  }

  if (!writeRegister(reg::kPower, reg::kPowerToggle))
  {
    return false;
  }

  if (!writeRegister(reg::kMeasure, config_.enableVbusMonitoring ? reg::kMeasureVbus : kMeasureMdacOpen))
  {
    return false;
  }

  if (!writeRegister(reg::kSwitches0, 0x00))
  {
    return false;
  }

  uint8_t control2 = reg::kControl2Toggle | reg::kControl2SavePwr40ms;
  control2 |= static_cast<uint8_t>(encodeMode(mode) << reg::kControl2ModeShift);

  if (!writeRegister(reg::kControl2, control2))
  {
    return false;
  }

  status_ = PipPDStatus{};
  status_.mode = mode;

  return clearInterrupts();
}

bool PipPD::applyControl0(bool txStart, bool txFlush)
{
  uint8_t control0 = static_cast<uint8_t>(encodeSourceCurrent(config_.sourceCurrent) << reg::kControl0HostCurrentShift);
  if (txStart)
  {
    control0 |= reg::kControl0TxStart;
  }
  if (txFlush)
  {
    control0 |= reg::kControl0TxFlush;
  }
  return writeRegister(reg::kControl0, control0);
}

bool PipPD::applyPdOptions()
{
  uint8_t control1 = 0;
  if (config_.enableSopPrime)
  {
    control1 |= reg::kControl1EnSop1;
  }
  if (config_.enableSopDoublePrime)
  {
    control1 |= reg::kControl1EnSop2;
  }

  if (!writeRegister(reg::kControl1, control1))
  {
    return false;
  }

  uint8_t switches1 = reg::kSwitches1SpecRev20;
  if (config_.enableAutoCrc)
  {
    switches1 |= reg::kSwitches1AutoCrc;
  }

  return writeRegister(reg::kSwitches1, switches1);
}

bool PipPD::configureDetectionPath(PipPDCCLine line)
{
  uint8_t switches0 = 0;

  switch (line)
  {
  case PipPDCCLine::CC1:
    switches0 = reg::kSwitches0MeasureCc1;
    break;
  case PipPDCCLine::CC2:
    switches0 = reg::kSwitches0MeasureCc2;
    break;
  case PipPDCCLine::None:
    switches0 = 0;
    break;
  }

  if (status_.role == PipPDPowerRole::Sink)
  {
    switches0 |= reg::kSwitches0Pdwn1 | reg::kSwitches0Pdwn2;
  }
  else if (status_.role == PipPDPowerRole::Source)
  {
    if (status_.cc == PipPDCCLine::CC1)
    {
      switches0 |= reg::kSwitches0PuEn1;
    }
    else if (status_.cc == PipPDCCLine::CC2)
    {
      switches0 |= reg::kSwitches0PuEn2;
    }
  }

  return writeRegister(reg::kSwitches0, switches0);
}

bool PipPD::configureTransmitPath()
{
  if (status_.cc == PipPDCCLine::None)
  {
    return false;
  }

  uint8_t switches1 = reg::kSwitches1SpecRev20;
  if (config_.enableAutoCrc)
  {
    switches1 |= reg::kSwitches1AutoCrc;
  }

  if (status_.role == PipPDPowerRole::Source)
  {
    switches1 |= reg::kSwitches1PowerRole | reg::kSwitches1DataRole;
  }

  if (status_.cc == PipPDCCLine::CC1)
  {
    switches1 |= reg::kSwitches1TxCc1;
  }
  else if (status_.cc == PipPDCCLine::CC2)
  {
    switches1 |= reg::kSwitches1TxCc2;
  }

  return writeRegister(reg::kSwitches1, switches1);
}

bool PipPD::refreshStatus()
{
  PipPDInterrupts interrupts;
  if (!sampleInterrupts(interrupts))
  {
    return false;
  }

  interrupts_ = interrupts;

  uint8_t status0 = 0;
  uint8_t status1 = 0;
  uint8_t status1a = 0;
  if (!readRegister(reg::kStatus0, status0) ||
      !readRegister(reg::kStatus1, status1) ||
      !readRegister(reg::kStatus1A, status1a))
  {
    return false;
  }

  return updateAttachState(status0, status1, status1a);
}

bool PipPD::updateAttachState(uint8_t status0, uint8_t status1, uint8_t status1a)
{
  status_.mode = config_.mode;
  status_.vbusOk = (status0 & reg::kStatus0VbusOk) != 0;
  status_.activity = (status0 & reg::kStatus0Activity) != 0;
  status_.comparatorHigh = (status0 & reg::kStatus0Comp) != 0;
  status_.crcChecked = (status0 & reg::kStatus0CrcChk) != 0;
  status_.alert = (status0 & reg::kStatus0Alert) != 0;
  status_.wake = (status0 & reg::kStatus0Wake) != 0;
  status_.bcLevel = status0 & reg::kStatus0BcLevelMask;
  status_.rxEmpty = (status1 & reg::kStatus1RxEmpty) != 0;
  status_.rxFull = (status1 & reg::kStatus1RxFull) != 0;
  status_.txEmpty = (status1 & reg::kStatus1TxEmpty) != 0;
  status_.txFull = (status1 & reg::kStatus1TxFull) != 0;
  status_.overCurrent = (status1 & reg::kStatus1Ocp) != 0;
  status_.overTemperature = (status1 & reg::kStatus1OverTemp) != 0;

  const ToggleResult toggle = decodeToggleResult(status1a);
  status_.toggleRunning = (toggle == ToggleResult::Running);
  status_.audioAccessory = (toggle == ToggleResult::AudioAccessory);

  switch (toggle)
  {
  case ToggleResult::SourceCC1:
    status_.attached = true;
    status_.role = PipPDPowerRole::Source;
    status_.cc = PipPDCCLine::CC1;
    status_.sinkCurrent = PipPDSinkCurrent::Unknown;
    return configureDetectionPath(PipPDCCLine::CC1);

  case ToggleResult::SourceCC2:
    status_.attached = true;
    status_.role = PipPDPowerRole::Source;
    status_.cc = PipPDCCLine::CC2;
    status_.sinkCurrent = PipPDSinkCurrent::Unknown;
    return configureDetectionPath(PipPDCCLine::CC2);

  case ToggleResult::SinkCC1:
    status_.attached = true;
    status_.role = PipPDPowerRole::Sink;
    status_.cc = PipPDCCLine::CC1;
    if (!configureDetectionPath(PipPDCCLine::CC1))
    {
      return false;
    }
    return updateSinkCurrent();

  case ToggleResult::SinkCC2:
    status_.attached = true;
    status_.role = PipPDPowerRole::Sink;
    status_.cc = PipPDCCLine::CC2;
    if (!configureDetectionPath(PipPDCCLine::CC2))
    {
      return false;
    }
    return updateSinkCurrent();

  case ToggleResult::AudioAccessory:
    status_.attached = true;
    status_.role = PipPDPowerRole::Source;
    status_.cc = PipPDCCLine::CC1;
    status_.sinkCurrent = PipPDSinkCurrent::Unknown;
    return configureDetectionPath(PipPDCCLine::CC1);

  case ToggleResult::Running:
  case ToggleResult::Unknown:
    status_.attached = false;
    status_.role = PipPDPowerRole::Unknown;
    status_.cc = PipPDCCLine::None;
    status_.sinkCurrent = PipPDSinkCurrent::Unknown;
    return true;
  }

  return true;
}

bool PipPD::updateSinkCurrent()
{
  uint8_t status0 = 0;
  if (!readRegister(reg::kStatus0, status0))
  {
    return false;
  }

  status_.vbusOk = (status0 & reg::kStatus0VbusOk) != 0;
  status_.activity = (status0 & reg::kStatus0Activity) != 0;
  status_.comparatorHigh = (status0 & reg::kStatus0Comp) != 0;
  status_.bcLevel = status0 & reg::kStatus0BcLevelMask;
  status_.sinkCurrent = decodeSinkCurrent(status_.bcLevel);

  if (!status_.vbusOk)
  {
    return applyMode(config_.mode);
  }

  return true;
}

bool PipPD::sampleInterrupts(PipPDInterrupts &interrupts)
{
  uint8_t main = 0;
  uint8_t a = 0;
  uint8_t b = 0;
  if (!readRegister(reg::kInterrupt, main) ||
      !readRegister(reg::kInterruptA, a) ||
      !readRegister(reg::kInterruptB, b))
  {
    return false;
  }

  interrupts = decodeInterrupts(main, a, b);
  return true;
}

bool PipPD::sampleComparator(bool &levelHigh)
{
  uint8_t status0 = 0;
  if (!readRegister(reg::kStatus0, status0))
  {
    return false;
  }

  levelHigh = (status0 & reg::kStatus0Comp) != 0;
  return true;
}

bool PipPD::restoreMeasurementState(uint8_t switches0, uint8_t measure)
{
  return writeRegister(reg::kSwitches0, switches0) &&
         writeRegister(reg::kMeasure, measure);
}

uint8_t PipPD::encodeMode(PipPDMode mode)
{
  switch (mode)
  {
  case PipPDMode::DualRole:
    return 0x01;
  case PipPDMode::Sink:
    return 0x02;
  case PipPDMode::Source:
    return 0x03;
  }

  return 0x01;
}

uint8_t PipPD::encodeSourceCurrent(PipPDSourceCurrent current)
{
  switch (current)
  {
  case PipPDSourceCurrent::None:
    return 0x00;
  case PipPDSourceCurrent::UsbDefault:
    return 0x01;
  case PipPDSourceCurrent::TypeC1_5A:
    return 0x02;
  case PipPDSourceCurrent::TypeC3_0A:
    return 0x03;
  }

  return 0x01;
}

PipPDSinkCurrent PipPD::decodeSinkCurrent(uint8_t bcLevel)
{
  switch (bcLevel & reg::kStatus0BcLevelMask)
  {
  case 0x00:
    return PipPDSinkCurrent::None;
  case 0x01:
    return PipPDSinkCurrent::UsbDefault;
  case 0x02:
    return PipPDSinkCurrent::TypeC1_5A;
  case 0x03:
    return PipPDSinkCurrent::TypeC3_0A;
  }

  return PipPDSinkCurrent::Unknown;
}

PipPD::ToggleResult PipPD::decodeToggleResult(uint8_t status1a)
{
  switch ((status1a & reg::kStatus1AToggleMask) >> reg::kStatus1AToggleShift)
  {
  case 0x00:
    return ToggleResult::Running;
  case 0x01:
    return ToggleResult::SourceCC1;
  case 0x02:
    return ToggleResult::SourceCC2;
  case 0x05:
    return ToggleResult::SinkCC1;
  case 0x06:
    return ToggleResult::SinkCC2;
  case 0x07:
    return ToggleResult::AudioAccessory;
  default:
    return ToggleResult::Unknown;
  }
}

PipPDInterrupts PipPD::decodeInterrupts(uint8_t main, uint8_t a, uint8_t b)
{
  PipPDInterrupts interrupts;
  interrupts.main = main;
  interrupts.a = a;
  interrupts.b = b;

  interrupts.vbusOk = (main & reg::kInterruptMainVbusOk) != 0;
  interrupts.activity = (main & reg::kInterruptMainActivity) != 0;
  interrupts.compChanged = (main & reg::kInterruptMainCompChanged) != 0;
  interrupts.crcChecked = (main & reg::kInterruptMainCrcChecked) != 0;
  interrupts.alert = (main & reg::kInterruptMainAlert) != 0;
  interrupts.wake = (main & reg::kInterruptMainWake) != 0;
  interrupts.collision = (main & reg::kInterruptMainCollision) != 0;
  interrupts.bcLevelChanged = (main & reg::kInterruptMainBcLevel) != 0;

  interrupts.ocpOrTemp = (a & reg::kInterruptAOcpTemp) != 0;
  interrupts.toggleDone = (a & reg::kInterruptAToggleDone) != 0;
  interrupts.softFail = (a & reg::kInterruptASoftFail) != 0;
  interrupts.retryFail = (a & reg::kInterruptARetryFail) != 0;
  interrupts.hardResetSent = (a & reg::kInterruptAHardSent) != 0;
  interrupts.txSent = (a & reg::kInterruptATxSent) != 0;
  interrupts.softResetReceived = (a & reg::kInterruptASoftReset) != 0;
  interrupts.hardResetReceived = (a & reg::kInterruptAHardReset) != 0;
  interrupts.goodCrcSent = (b & reg::kInterruptBGoodCrcSent) != 0;

  return interrupts;
}
