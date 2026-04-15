#include "SinkPolicy.h"
#include <stdarg.h>

namespace
{

  constexpr uint32_t kSourceCapsTimeoutMs = 1200;
  constexpr uint32_t kAcceptTimeoutMs = 600;
  constexpr uint32_t kPsRdyTimeoutMs = 1200;
  constexpr uint32_t kErrorRecoveryMs = 120;
  constexpr uint8_t kMaxRetries = 2;

  const char *stateName(SinkState state)
  {
    switch (state)
    {
    case Idle:
      return "Idle";
    case Unattached:
      return "Unattached";
    case WaitAttach:
      return "WaitAttach";
    case WaitSourceCaps:
      return "WaitSourceCaps";
    case EvaluateCapabilities:
      return "EvaluateCapabilities";
    case SendRequest:
      return "SendRequest";
    case WaitAccept:
      return "WaitAccept";
    case WaitPsRdy:
      return "WaitPsRdy";
    case Ready:
      return "Ready";
    case ErrorRecovery:
      return "ErrorRecovery";
    }

    return "Unknown";
  }

}

bool SinkPolicy::begin(const SinkPreferences &preferences)
{
  preferences_ = preferences;
  clearNegotiation();
  lastError_ = NoError;
  txMessageId_ = 0;
  retryCount_ = 0;

  if (!phy_.setMode(Sink) ||
      !phy_.enableAutoCrc(true) ||
      !phy_.flushRxFifo() ||
      !phy_.flushTxFifo() ||
      !phy_.restartDetection())
  {
    state_ = Idle;
    lastError_ = PhyFailure;
    return false;
  }

  transitionTo(WaitAttach);
  return true;
}

bool SinkPolicy::update()
{
  if (state_ == Idle)
  {
    return true;
  }

  if (!refreshPhy())
  {
    return false;
  }

  const auto &interrupts = phy_.lastInterrupts();
  const auto &status = phy_.status();
  const auto now = millis();

  if (interrupts.hardResetReceived)
  {
    logMessage("hard reset received");
    enterErrorRecovery(HardResetRecovery, false);
  }

  if (state_ != Idle &&
      state_ != Unattached &&
      state_ != WaitAttach &&
      !status.attached)
  {
    logMessage("detach detected");
    clearNegotiation();
    setError(Detached);
    transitionTo(Unattached);
  }

  if (state_ == Unattached)
  {
    transitionTo(WaitAttach);
  }

  if (state_ == WaitAttach && status.attached)
  {
    clearNegotiation();
    transitionTo(WaitSourceCaps);

    if (!requestSourceCapabilities())
    {
      enterErrorRecovery(RequestTransmitFailed, true);
    }
  }

  if (!status.rxEmpty)
  {
    RxMessage message;
    if (!protocol_.receiveMessage(message))
    {
      logMessage("protocol rx parse failed");
      enterErrorRecovery(ProtocolFailure, false);
      return false;
    }

    if (!handleReceivedMessage(message))
    {
      return false;
    }
  }

  switch (state_)
  {
  case EvaluateCapabilities:
    if (!chooseContract())
    {
      if (shouldRetry())
      {
        ++retryCount_;
        transitionTo(WaitSourceCaps);
        if (!requestSourceCapabilities())
        {
          enterErrorRecovery(RequestTransmitFailed, true);
          return false;
        }
        return true;
      }

      enterErrorRecovery(NoMatchingPdo, true);
      return true;
    }

    transitionTo(SendRequest);
    break;

  case SendRequest:
    if (!sendRequest())
    {
      if (shouldRetry())
      {
        ++retryCount_;
        transitionTo(WaitSourceCaps);
        if (!requestSourceCapabilities())
        {
          enterErrorRecovery(RequestTransmitFailed, true);
          return false;
        }
        return true;
      }

      enterErrorRecovery(RequestTransmitFailed, true);
      return false;
    }

    transitionTo(WaitAccept);
    break;

  case WaitSourceCaps:
    if (now >= deadlineMs_)
    {
      logMessage("source capabilities timeout");
      if (shouldRetry())
      {
        ++retryCount_;
        if (!requestSourceCapabilities())
        {
          enterErrorRecovery(RequestTransmitFailed, true);
          return false;
        }
      }
      else
      {
        enterErrorRecovery(SourceCapsTimeout, true);
      }
    }
    break;

  case WaitAccept:
    if (now >= deadlineMs_)
    {
      logMessage("accept timeout");
      if (shouldRetry())
      {
        ++retryCount_;
        transitionTo(SendRequest);
      }
      else
      {
        enterErrorRecovery(AcceptTimeout, true);
      }
    }
    break;

  case WaitPsRdy:
    if (now >= deadlineMs_)
    {
      logMessage("ps_rdy timeout");
      if (shouldRetry())
      {
        ++retryCount_;
        transitionTo(SendRequest);
      }
      else
      {
        enterErrorRecovery(PsRdyTimeout, true);
      }
    }
    break;

  case ErrorRecovery:
    if (now >= deadlineMs_)
    {
      if (!phy_.flushRxFifo() || !phy_.flushTxFifo() || !phy_.restartDetection())
      {
        setError(PhyFailure);
        return false;
      }

      clearNegotiation();
      transitionTo(WaitAttach);
    }
    break;

  case Idle:
  case Unattached:
  case WaitAttach:
  case Ready:
    break;
  }

  return true;
}

void SinkPolicy::transitionTo(SinkState nextState)
{
  if (state_ == nextState)
  {
    return;
  }

  logMessage("state: %s -> %s", stateName(state_), stateName(nextState));
  state_ = nextState;

  switch (state_)
  {
  case WaitSourceCaps:
    deadlineMs_ = millis() + kSourceCapsTimeoutMs;
    break;
  case WaitAccept:
    deadlineMs_ = millis() + kAcceptTimeoutMs;
    break;
  case WaitPsRdy:
    deadlineMs_ = millis() + kPsRdyTimeoutMs;
    break;
  case ErrorRecovery:
    deadlineMs_ = millis() + kErrorRecoveryMs;
    break;
  default:
    deadlineMs_ = 0;
    break;
  }
}

void SinkPolicy::setError(SinkError error)
{
  lastError_ = error;
}

void SinkPolicy::clearNegotiation()
{
  contract_ = {};
  pendingContract_ = {};
  sourceCapabilities_ = {};
  sourceCapabilitiesValid_ = false;
  retryCount_ = 0;
}

void SinkPolicy::enterErrorRecovery(SinkError error, bool sendHardReset)
{
  setError(error);

  if (sendHardReset && phy_.attached())
  {
    if (phy_.sendHardReset())
    {
      logMessage("hard reset sent");
    }
    else
    {
      logMessage("hard reset send failed");
      setError(PhyFailure);
    }
  }

  transitionTo(ErrorRecovery);
}

bool SinkPolicy::refreshPhy()
{
  Interrupts interrupts{};
  if (phy_.hasInterrupt() && !phy_.readInterrupts(interrupts))
  {
    setError(PhyFailure);
    return false;
  }

  if (!phy_.update())
  {
    setError(PhyFailure);
    return false;
  }

  return true;
}

bool SinkPolicy::handleReceivedMessage(const RxMessage &message)
{
  logMessage("rx packet token=0x%02X objects=%u type=%u",
             message.rawToken,
             message.packet.header.dataObjectCount,
             message.packet.header.messageType);

  if (Protocol::isControlMessage(message.packet))
  {
    return handleControlMessage(message.packet);
  }

  return handleDataMessage(message.packet);
}

bool SinkPolicy::handleControlMessage(const PdPacket &packet)
{
  switch (Protocol::controlType(packet))
  {
  case CtrlAccept:
    logMessage("rx Accept");
    if (state_ == WaitAccept)
    {
      transitionTo(WaitPsRdy);
    }
    break;

  case CtrlPsRdy:
    logMessage("rx PS_RDY");
    if (state_ == WaitPsRdy)
    {
      contract_ = pendingContract_;
      contract_.valid = true;
      retryCount_ = 0;
      setError(NoError);
      transitionTo(Ready);
    }
    break;

  case CtrlReject:
    logMessage("rx Reject");
    enterErrorRecovery(RequestRejected, false);
    break;

  case CtrlWait:
    logMessage("rx Wait");
    enterErrorRecovery(RequestWait, false);
    break;

  case CtrlSoftReset:
    logMessage("rx Soft_Reset");
    enterErrorRecovery(HardResetRecovery, true);
    break;

  default:
    break;
  }

  return true;
}

bool SinkPolicy::handleDataMessage(const PdPacket &packet)
{
  if (!Protocol::isSourceCapabilities(packet))
  {
    return true;
  }

  if (!Protocol::extractSourceCapabilities(packet, sourceCapabilities_))
  {
    enterErrorRecovery(InvalidSourceCaps, false);
    return false;
  }

  sourceCapabilitiesValid_ = sourceCapabilities_.count != 0;
  if (!sourceCapabilitiesValid_)
  {
    enterErrorRecovery(InvalidSourceCaps, false);
    return false;
  }

  logMessage("rx Source_Capabilities count=%u", sourceCapabilities_.count);
  retryCount_ = 0;
  transitionTo(EvaluateCapabilities);
  return true;
}

bool SinkPolicy::requestSourceCapabilities()
{
  PdPacket packet{};
  if (!buildControlPacket(CtrlGetSourceCap, packet))
  {
    return false;
  }

  logMessage("tx Get_Source_Cap retry=%u", retryCount_);
  if (!protocol_.transmitSop(packet))
  {
    return false;
  }

  txMessageId_ = static_cast<uint8_t>((txMessageId_ + 1) & 0x07U);
  deadlineMs_ = millis() + kSourceCapsTimeoutMs;
  return true;
}

bool SinkPolicy::chooseContract()
{
  pendingContract_ = {};

  const auto fixed = selectFixedPdo();
  if (!fixed.valid)
  {
    logMessage("no matching fixed PDO");
    setError(NoMatchingPdo);
    return false;
  }

  pendingContract_.valid = false;
  pendingContract_.pps = false;
  pendingContract_.objectPosition = fixed.objectPosition;
  pendingContract_.rawPdo = fixed.rawPdo;
  pendingContract_.voltageMv = fixed.pdo.voltageMv;
  pendingContract_.operatingCurrentMa = fixed.pdo.currentMa;
  pendingContract_.maximumCurrentMa = fixed.pdo.currentMa;
  pendingContract_.powerMw = fixed.powerMw;

  FixedRequestDataObject rdo;
  rdo.objectPosition = fixed.objectPosition;
  rdo.operatingCurrentMa = fixed.pdo.currentMa;
  rdo.maximumCurrentMa = fixed.pdo.currentMa;
  rdo.usbCommunicationsCapable = true;
  pendingContract_.rawRdo = Protocol::makeFixedRequest(rdo);

  logMessage("selected PDO%u %umV %umA %lumW",
             fixed.objectPosition,
             fixed.pdo.voltageMv,
             fixed.pdo.currentMa,
             static_cast<unsigned long>(fixed.powerMw));
  return true;
}

bool SinkPolicy::sendRequest()
{
  PdPacket packet{};
  if (!buildRequestPacket(packet))
  {
    return false;
  }

  logMessage("tx Request PDO%u %umV %umA",
             pendingContract_.objectPosition,
             pendingContract_.voltageMv,
             pendingContract_.operatingCurrentMa);
  if (!protocol_.transmitSop(packet))
  {
    return false;
  }

  txMessageId_ = static_cast<uint8_t>((txMessageId_ + 1) & 0x07U);
  return true;
}

bool SinkPolicy::buildControlPacket(ControlMessageType type, PdPacket &packet) const
{
  packet = {};
  packet.header.extended = false;
  packet.header.dataObjectCount = 0;
  packet.header.messageId = txMessageId_ & 0x07U;
  packet.header.powerRole = false;
  packet.header.specRevision = Rev20;
  packet.header.dataRole = false;
  packet.header.messageType = static_cast<uint8_t>(type);
  packet.header.isDataMessage = false;
  return true;
}

bool SinkPolicy::buildRequestPacket(PdPacket &packet) const
{
  if (pendingContract_.objectPosition == 0)
  {
    return false;
  }

  packet = {};
  packet.header.extended = false;
  packet.header.dataObjectCount = 1;
  packet.header.messageId = txMessageId_ & 0x07U;
  packet.header.powerRole = false;
  packet.header.specRevision = Rev20;
  packet.header.dataRole = false;
  packet.header.messageType = DataRequest;
  packet.header.isDataMessage = true;
  packet.objects[0] = pendingContract_.rawRdo;
  return true;
}

bool SinkPolicy::shouldRetry() const
{
  return retryCount_ < kMaxRetries;
}

SinkPolicy::FixedSelection SinkPolicy::selectFixedPdo() const
{
  FixedSelection best{};

  for (uint8_t index = 0; index < sourceCapabilities_.count; ++index)
  {
    const auto rawPdo = sourceCapabilities_.raw[index];
    if (Protocol::pdoType(rawPdo) != FixedSupply)
    {
      continue;
    }

    const auto pdo = Protocol::parseFixedSourcePdo(rawPdo);
    const auto powerMw = static_cast<uint32_t>(pdo.voltageMv) * static_cast<uint32_t>(pdo.currentMa) / 1000U;

    if (pdo.voltageMv < preferences_.minVoltageMv ||
        pdo.voltageMv > preferences_.maxVoltageMv ||
        pdo.currentMa < preferences_.minCurrentMa ||
        powerMw < preferences_.minPowerMw)
    {
      continue;
    }

    FixedSelection candidate;
    candidate.valid = true;
    candidate.objectPosition = static_cast<uint8_t>(index + 1);
    candidate.rawPdo = rawPdo;
    candidate.pdo = pdo;
    candidate.powerMw = powerMw;

    if (!best.valid || isBetterFixedChoice(candidate, best, preferences_.preference))
    {
      best = candidate;
    }
  }

  return best;
}

bool SinkPolicy::isBetterFixedChoice(const FixedSelection &candidate, const FixedSelection &current, PowerPreference preference)
{
  switch (preference)
  {
  case PreferMaxVoltage:
    if (candidate.pdo.voltageMv != current.pdo.voltageMv)
    {
      return candidate.pdo.voltageMv > current.pdo.voltageMv;
    }
    if (candidate.powerMw != current.powerMw)
    {
      return candidate.powerMw > current.powerMw;
    }
    return candidate.pdo.currentMa > current.pdo.currentMa;

  case PreferMaxCurrent:
    if (candidate.pdo.currentMa != current.pdo.currentMa)
    {
      return candidate.pdo.currentMa > current.pdo.currentMa;
    }
    if (candidate.powerMw != current.powerMw)
    {
      return candidate.powerMw > current.powerMw;
    }
    return candidate.pdo.voltageMv > current.pdo.voltageMv;

  case PreferMaxPower:
    if (candidate.powerMw != current.powerMw)
    {
      return candidate.powerMw > current.powerMw;
    }
    if (candidate.pdo.voltageMv != current.pdo.voltageMv)
    {
      return candidate.pdo.voltageMv > current.pdo.voltageMv;
    }
    return candidate.pdo.currentMa > current.pdo.currentMa;
  }

  return false;
}

void SinkPolicy::logMessage(const char *format, ...)
{
  if (logStream_ == nullptr)
  {
    return;
  }

  char buffer[128]{};
  va_list args;
  va_start(args, format);
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);

  logStream_->print(F("[SinkPolicy] "));
  logStream_->println(buffer);
}