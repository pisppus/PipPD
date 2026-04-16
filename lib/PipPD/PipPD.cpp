#include "PipPD.h"
#include "Registers.h"

namespace
{

  using namespace pippd_detail;

  constexpr uint8_t kMeasureMdacOpen = 0x00;

}

bool PipPD::begin(const Config &config)
{
  config_ = config;
  deviceId_ = {};
  status_ = {};
  interrupts_ = {};
  online_ = false;
  communicationMode_ = false;

  if (config_.wire == nullptr)
  {
    return false;
  }

  if (config_.interruptPin >= 0)
  {
    pinMode(config_.interruptPin, INPUT_PULLUP);
  }

  if (!readDeviceIdInternal() || !initializeChip())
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
  return online_ && refreshStatus();
}

bool PipPD::restartDetection()
{
  return applyMode(config_.mode);
}

bool PipPD::stopDetection()
{
  if (!writeRegister(reg::kControl2, 0x00) || !writeRegister(reg::kSwitches0, 0x00))
  {
    return false;
  }

  status_.attached = false;
  status_.toggleRunning = false;
  status_.role.reset();
  status_.cc = None;
  status_.sinkCurrent = UnknownCurrent;
  communicationMode_ = false;
  return true;
}

bool PipPD::setMode(Mode mode)
{
  config_.mode = mode;
  return applyMode(mode);
}

bool PipPD::setSpecRevision(SpecRevision revision)
{
  config_.specRevision = revision;
  return applyPdOptions();
}

bool PipPD::setSourceCurrent(Current current)
{
  config_.sourceCurrent = current;
  return applyControl0();
}

bool PipPD::readInterrupts(Interrupts &interrupts)
{
  if (!online_ || !sampleInterrupts(interrupts))
  {
    return false;
  }

  interrupts_ = interrupts;
  return true;
}

bool PipPD::clearInterrupts()
{
  Interrupts ignored;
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

bool PipPD::enableSopPrime(bool enabled)
{
  config_.enableSopPrime = enabled;
  return applyPdOptions();
}

bool PipPD::enableSopDoublePrime(bool enabled)
{
  config_.enableSopDoublePrime = enabled;
  return applyPdOptions();
}

bool PipPD::sendHardReset()
{
  return configureTransmitPath() &&
         writeRegister(reg::kControl3, static_cast<uint8_t>(reg::kControl3SendHardReset |
                                                           reg::kControl3AutoRetry |
                                                           (0x03U << reg::kControl3RetriesShift)));
}

bool PipPD::prepareTransmit()
{
  return configureTransmitPath();
}

bool PipPD::writeTxFifo(const uint8_t *data, size_t size)
{
  return data != nullptr && size > 0 && size <= 32 && writeRegisters(reg::kFifo, data, size);
}

bool PipPD::readRxFifo(uint8_t *data, size_t size)
{
  return data != nullptr && size > 0 && readRegisters(reg::kFifo, data, size);
}

bool PipPD::startTransmit()
{
  return configureTransmitPath() && applyControl0(true, false);
}

bool PipPD::measureCC(CCLine line, uint8_t mdac, bool &levelHigh)
{
  if (line == None)
  {
    return false;
  }

  uint8_t oldSwitches0 = 0;
  uint8_t oldMeasure = 0;
  if (!readRegister(reg::kSwitches0, oldSwitches0) || !readRegister(reg::kMeasure, oldMeasure))
  {
    return false;
  }

  const auto switches0 = static_cast<uint8_t>(line == CC1 ? reg::kSwitches0MeasureCc1 : reg::kSwitches0MeasureCc2);
  const auto measure = static_cast<uint8_t>(mdac & reg::kMeasureMdacMask);
  if (!writeRegister(reg::kSwitches0, switches0) || !writeRegister(reg::kMeasure, measure))
  {
    return false;
  }

  delayMicroseconds(50);
  const auto measured = sampleComparator(levelHigh);
  return restoreMeasurementState(oldSwitches0, oldMeasure) && measured;
}

bool PipPD::measureVBUS(uint8_t mdac, bool &levelHigh)
{
  uint8_t oldSwitches0 = 0;
  uint8_t oldMeasure = 0;
  if (!readRegister(reg::kSwitches0, oldSwitches0) || !readRegister(reg::kMeasure, oldMeasure))
  {
    return false;
  }

  const auto measure = static_cast<uint8_t>(reg::kMeasureVbus | (mdac & reg::kMeasureMdacMask));
  if (!writeRegister(reg::kSwitches0, 0x00) || !writeRegister(reg::kMeasure, measure))
  {
    return false;
  }

  delayMicroseconds(50);
  const auto measured = sampleComparator(levelHigh);
  return restoreMeasurementState(oldSwitches0, oldMeasure) && measured;
}

bool PipPD::scanCC(CCLine line, ThresholdScan &scan, uint8_t maxMdac)
{
  return runThresholdScan(false, line, scan, maxMdac);
}

bool PipPD::scanVBUS(ThresholdScan &scan, uint8_t maxMdac)
{
  return runThresholdScan(true, None, scan, maxMdac);
}

bool PipPD::readDebugRegisters(DebugRegisters &debug)
{
  return readRegister(reg::kSwitches0, debug.switches0) &&
         readRegister(reg::kSwitches1, debug.switches1) &&
         readRegister(reg::kMeasure, debug.measure) &&
         readRegister(reg::kControl0, debug.control0) &&
         readRegister(reg::kControl1, debug.control1) &&
         readRegister(reg::kControl2, debug.control2) &&
         readRegister(reg::kControl3, debug.control3) &&
         readRegister(reg::kPower, debug.power) &&
         readRegister(reg::kStatus0A, debug.status0a) &&
         readRegister(reg::kStatus1A, debug.status1a) &&
         readRegister(reg::kStatus0, debug.status0) &&
         readRegister(reg::kStatus1, debug.status1);
}

bool PipPD::hasInterrupt() const
{
  return config_.interruptPin >= 0 && digitalRead(config_.interruptPin) == LOW;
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

  deviceId_ = {
      .raw = raw,
      .version = static_cast<uint8_t>((raw >> 4) & 0x0F),
      .product = static_cast<uint8_t>((raw >> 2) & 0x03),
      .revision = static_cast<uint8_t>(raw & 0x03),
  };
  return true;
}

bool PipPD::initializeChip()
{
  return readDeviceIdInternal() &&
         writeRegister(reg::kPower, reg::kPowerAll) &&
         writeRegister(reg::kMask, 0x00) &&
         writeRegister(reg::kMaskA, 0x00) &&
         writeRegister(reg::kMaskB, 0x00) &&
         configurePdEngine() &&
         flushRxFifo() &&
         applyPdOptions() &&
         applyMode(config_.mode) &&
         refreshStatus();
}

bool PipPD::configurePdEngine()
{
  return writeRegister(reg::kPower, reg::kPowerAll) &&
         writeRegister(reg::kControl3, static_cast<uint8_t>(reg::kControl3AutoRetry |
                                                           (0x03U << reg::kControl3RetriesShift)));
}

bool PipPD::applyMode(Mode mode)
{
  if (!applyControl0() ||
      !writeRegister(reg::kPower, reg::kPowerAll) ||
      !writeRegister(reg::kMeasure, config_.enableVbusMonitoring ? reg::kMeasureVbus : kMeasureMdacOpen) ||
      !writeRegister(reg::kSwitches0, 0x00))
  {
    return false;
  }

  auto control2 = static_cast<uint8_t>(reg::kControl2Toggle | reg::kControl2SavePwr40ms);
  control2 |= static_cast<uint8_t>(encodeMode(mode) << reg::kControl2ModeShift);
  if (!writeRegister(reg::kControl2, control2))
  {
    return false;
  }

  status_ = {};
  status_.mode = mode;
  communicationMode_ = false;
  return clearInterrupts();
}

bool PipPD::applyControl0(bool txStart, bool txFlush)
{
  auto control0 = static_cast<uint8_t>(encodeCurrent(config_.sourceCurrent) << reg::kControl0HostCurrentShift);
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
  auto control1 = static_cast<uint8_t>((config_.enableSopPrime ? reg::kControl1EnSop1 : 0) |
                                       (config_.enableSopDoublePrime ? reg::kControl1EnSop2 : 0));
  if (!writeRegister(reg::kControl1, control1))
  {
    return false;
  }

  auto switches1 = static_cast<uint8_t>(((static_cast<uint8_t>(config_.specRevision) << reg::kSwitches1SpecRevShift) & reg::kSwitches1SpecRevMask) |
                                        (config_.enableAutoCrc ? reg::kSwitches1AutoCrc : 0));
  return writeRegister(reg::kSwitches1, switches1);
}

bool PipPD::configureDetectionPath(CCLine line)
{
  uint8_t switches0 = 0;
  switch (line)
  {
  case CC1:
    switches0 = reg::kSwitches0MeasureCc1;
    break;
  case CC2:
    switches0 = reg::kSwitches0MeasureCc2;
    break;
  case None:
    break;
  }

  if (status_.role == Sink && config_.enableInternalPullDowns)
  {
    switches0 |= reg::kSwitches0Pdwn1 | reg::kSwitches0Pdwn2;
  }
  else if (status_.role == Source)
  {
    switches0 |= (status_.cc == CC1) ? reg::kSwitches0PuEn1 : reg::kSwitches0PuEn2;
  }

  return writeRegister(reg::kSwitches0, switches0);
}

bool PipPD::configureTransmitPath()
{
  if (status_.cc == None)
  {
    return false;
  }

  auto switches1 = static_cast<uint8_t>(((static_cast<uint8_t>(config_.specRevision) << reg::kSwitches1SpecRevShift) & reg::kSwitches1SpecRevMask) |
                                        (config_.enableAutoCrc ? reg::kSwitches1AutoCrc : 0));
  if (status_.role == Source)
  {
    switches1 |= reg::kSwitches1PowerRole | reg::kSwitches1DataRole;
  }
  switches1 |= (status_.cc == CC1) ? reg::kSwitches1TxCc1 : reg::kSwitches1TxCc2;
  const auto control2 = static_cast<uint8_t>(encodeMode(config_.mode) << reg::kControl2ModeShift);
  if (!writeRegister(reg::kControl2, control2) ||
      !writeRegister(reg::kSwitches1, switches1))
  {
    return false;
  }

  communicationMode_ = true;
  return true;
}

bool PipPD::refreshStatus()
{
  Interrupts interrupts;
  uint8_t status0 = 0;
  uint8_t status1 = 0;
  uint8_t status1a = 0;

  if (!sampleInterrupts(interrupts) ||
      !readRegister(reg::kStatus0, status0) ||
      !readRegister(reg::kStatus1, status1) ||
      !readRegister(reg::kStatus1A, status1a))
  {
    return false;
  }

  interrupts_ = interrupts;
  return updateAttachState(status0, status1, status1a);
}

bool PipPD::updateAttachState(uint8_t status0, uint8_t status1, uint8_t status1a)
{
  status_.status0 = status0;
  status_.status1 = status1;
  status_.status1a = status1a;
  status_.toggleCode = static_cast<uint8_t>((status1a & reg::kStatus1AToggleMask) >> reg::kStatus1AToggleShift);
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

  if (communicationMode_)
  {
    if (!status_.vbusOk)
    {
      communicationMode_ = false;
      status_.attached = false;
      status_.toggleRunning = false;
      status_.audioAccessory = false;
      status_.role.reset();
      status_.cc = None;
      status_.sinkCurrent = UnknownCurrent;
      return true;
    }

    status_.attached = true;
    status_.toggleRunning = false;
    if (status_.role == Sink)
    {
      return configureDetectionPath(status_.cc) && updateSinkCurrent();
    }
    return configureDetectionPath(status_.cc);
  }

  switch (const auto toggle = decodeToggleResult(status1a); toggle)
  {
  case ToggleResult::SourceCC1:
    status_.attached = true;
    status_.toggleRunning = false;
    status_.audioAccessory = false;
    status_.role = Source;
    status_.cc = CC1;
    status_.sinkCurrent = UnknownCurrent;
    return configureDetectionPath(CC1) && configureTransmitPath();

  case ToggleResult::SourceCC2:
    status_.attached = true;
    status_.toggleRunning = false;
    status_.audioAccessory = false;
    status_.role = Source;
    status_.cc = CC2;
    status_.sinkCurrent = UnknownCurrent;
    return configureDetectionPath(CC2) && configureTransmitPath();

  case ToggleResult::SinkCC1:
    status_.attached = true;
    status_.toggleRunning = false;
    status_.audioAccessory = false;
    status_.role = Sink;
    status_.cc = CC1;
    return configureDetectionPath(CC1) && configureTransmitPath() && updateSinkCurrent();

  case ToggleResult::SinkCC2:
    status_.attached = true;
    status_.toggleRunning = false;
    status_.audioAccessory = false;
    status_.role = Sink;
    status_.cc = CC2;
    return configureDetectionPath(CC2) && configureTransmitPath() && updateSinkCurrent();

  case ToggleResult::AudioAccessory:
    status_.attached = true;
    status_.toggleRunning = false;
    status_.audioAccessory = true;
    status_.role = Source;
    status_.cc = CC1;
    status_.sinkCurrent = UnknownCurrent;
    return configureDetectionPath(CC1) && configureTransmitPath();

  case ToggleResult::Running:
    status_.attached = false;
    status_.toggleRunning = true;
    status_.audioAccessory = false;
    status_.role.reset();
    status_.cc = None;
    status_.sinkCurrent = UnknownCurrent;
    return true;

  case ToggleResult::Unknown:
    status_.attached = false;
    status_.toggleRunning = false;
    status_.audioAccessory = false;
    status_.role.reset();
    status_.cc = None;
    status_.sinkCurrent = UnknownCurrent;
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
  status_.sinkCurrent = decodeCurrent(status_.bcLevel);
  return status_.vbusOk || applyMode(config_.mode);
}

bool PipPD::sampleInterrupts(Interrupts &interrupts)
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
  return writeRegister(reg::kSwitches0, switches0) && writeRegister(reg::kMeasure, measure);
}

bool PipPD::runThresholdScan(bool isVbus, CCLine line, ThresholdScan &scan, uint8_t maxMdac)
{
  scan = {};

  if (!isVbus && line == None)
  {
    return false;
  }

  if (maxMdac > reg::kMeasureMdacMask)
  {
    maxMdac = reg::kMeasureMdacMask;
  }

  bool levelHigh = false;
  bool lastLevel = false;
  bool hasLastLevel = false;
  bool seenHigh = false;
  bool seenLow = false;

  for (uint8_t mdac = 0; mdac <= maxMdac; ++mdac)
  {
    const bool ok = isVbus ? measureVBUS(mdac, levelHigh) : measureCC(line, mdac, levelHigh);
    if (!ok)
    {
      return false;
    }

    if (levelHigh)
    {
      seenHigh = true;
      scan.lastHighMdac = mdac;
    }
    else
    {
      seenLow = true;
      if (!scan.transitioned)
      {
        scan.firstLowMdac = mdac;
      }
    }

    if (hasLastLevel && lastLevel && !levelHigh)
    {
      scan.transitioned = true;
      scan.firstLowMdac = mdac;
      break;
    }

    lastLevel = levelHigh;
    hasLastLevel = true;
  }

  scan.valid = true;
  scan.alwaysHigh = seenHigh && !seenLow;
  scan.alwaysLow = seenLow && !seenHigh;
  return true;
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

Interrupts PipPD::decodeInterrupts(uint8_t main, uint8_t a, uint8_t b)
{
  return {
      .main = main,
      .a = a,
      .b = b,
      .vbusOk = (main & reg::kInterruptMainVbusOk) != 0,
      .activity = (main & reg::kInterruptMainActivity) != 0,
      .compChanged = (main & reg::kInterruptMainCompChanged) != 0,
      .crcChecked = (main & reg::kInterruptMainCrcChecked) != 0,
      .alert = (main & reg::kInterruptMainAlert) != 0,
      .wake = (main & reg::kInterruptMainWake) != 0,
      .collision = (main & reg::kInterruptMainCollision) != 0,
      .bcLevelChanged = (main & reg::kInterruptMainBcLevel) != 0,
      .ocpOrTemp = (a & reg::kInterruptAOcpTemp) != 0,
      .toggleDone = (a & reg::kInterruptAToggleDone) != 0,
      .softFail = (a & reg::kInterruptASoftFail) != 0,
      .retryFail = (a & reg::kInterruptARetryFail) != 0,
      .hardResetSent = (a & reg::kInterruptAHardSent) != 0,
      .txSent = (a & reg::kInterruptATxSent) != 0,
      .softResetReceived = (a & reg::kInterruptASoftReset) != 0,
      .hardResetReceived = (a & reg::kInterruptAHardReset) != 0,
      .goodCrcSent = (b & reg::kInterruptBGoodCrcSent) != 0,
  };
}
