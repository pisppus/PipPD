#include "SinkPolicy.h"
#include <stdarg.h>

namespace
{

  constexpr uint32_t kSourceCapsTimeoutMs = 1200;
  constexpr uint32_t kAcceptTimeoutMs = 600;
  constexpr uint32_t kPsRdyTimeoutMs = 1200;
  constexpr uint32_t kServiceTimeoutMs = 180;
  constexpr uint32_t kErrorRecoveryMs = 120;
  constexpr uint32_t kDetachDebounceMs = 80;
  constexpr uint8_t kMaxRetries = 2;
  constexpr uint16_t kPpsVoltageStepMv = 20;
  constexpr uint16_t kPpsCurrentStepMa = 50;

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

  const char *errorName(SinkError error)
  {
    switch (error)
    {
    case NoError:
      return "NoError";
    case PhyFailure:
      return "PhyFailure";
    case ProtocolFailure:
      return "ProtocolFailure";
    case SourceCapsTimeout:
      return "SourceCapsTimeout";
    case InvalidSourceCaps:
      return "InvalidSourceCaps";
    case NoMatchingPdo:
      return "NoMatchingPdo";
    case RequestTransmitFailed:
      return "RequestTransmitFailed";
    case Busy:
      return "Busy";
    case NoPdResponse:
      return "NoPdResponse";
    case AcceptTimeout:
      return "AcceptTimeout";
    case RequestRejected:
      return "RequestRejected";
    case RequestWait:
      return "RequestWait";
    case PsRdyTimeout:
      return "PsRdyTimeout";
    case PpsNotActive:
      return "PpsNotActive";
    case PpsRequestInvalid:
      return "PpsRequestInvalid";
    case PpsUpdateRejected:
      return "PpsUpdateRejected";
    case PpsUpdateTimeout:
      return "PpsUpdateTimeout";
    case HardResetRecovery:
      return "HardResetRecovery";
    case Detached:
      return "Detached";
    case RetryLimitReached:
      return "RetryLimitReached";
    }

    return "Unknown";
  }

}

bool SinkPolicy::begin(const SinkPreferences &preferences)
{
  preferences_ = preferences;
  clearNegotiation();
  clearServiceRequest();
  clearTrace();
  lastError_ = NoError;
  protocolRevision_ = preferences_.specRevision;
  txMessageId_ = 0;
  retryCount_ = 0;

  if (!phy_.setSpecRevision(preferences_.specRevision) ||
      !phy_.setMode(Sink) ||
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

  const auto interrupts = phy_.lastInterrupts();
  const auto status = phy_.status();
  const auto now = millis();

  if (interrupts.hardResetReceived)
  {
    logMessage("hard reset received");
    pushTrace(TraceHardReset, HardResetRecovery);
    enterErrorRecovery(HardResetRecovery, false);
  }
  if (interrupts.txSent)
  {
    logMessage("tx sent");
  }
  if (interrupts.retryFail)
  {
    logMessage("tx retry failed");
    if (state_ == WaitSourceCaps)
    {
      setError(NoPdResponse);
    }
  }
  if (interrupts.softFail)
  {
    logMessage("tx soft failed");
  }

  if (!handleDetach(status, now))
  {
    return false;
  }

  if (state_ == Unattached)
  {
    transitionTo(WaitAttach);
  }

  if (state_ == WaitAttach && status.attached)
  {
    clearNegotiation();
    pushTrace(TraceAttach);
    transitionTo(WaitSourceCaps);
  }

  if (!handleRx(status))
  {
    return false;
  }

  switch (state_)
  {
  case EvaluateCapabilities:
    if (!chooseContract())
    {
      return handleCapabilitySelectionFailure();
    }

    transitionTo(SendRequest);
    break;

  case SendRequest:
    if (!sendRequest())
    {
      return handleRequestSendFailure();
    }

    transitionTo(WaitAccept);
    break;

  case WaitSourceCaps:
  case WaitAccept:
  case WaitPsRdy:
    if (!handleActiveStateTimeout(now))
    {
      return false;
    }
    break;

  case Ready:
    if (!handleServiceTimeout(now))
    {
      return false;
    }
    break;

  case ErrorRecovery:
    if (now >= deadlineMs_)
    {
      logMessage("recovery: reset PHY and restart detection");
      if (!phy_.reset() || !phy_.flushRxFifo() || !phy_.flushTxFifo() || !phy_.restartDetection())
      {
        setError(PhyFailure);
        return false;
      }

      clearNegotiation();
      pushTrace(TraceErrorRecoveryExit);
      transitionTo(WaitAttach);
    }
    break;

  case Idle:
  case Unattached:
  case WaitAttach:
    break;
  }

  return true;
}

bool SinkPolicy::evaluateSourceCapabilities(const SourceCapabilities &caps, SinkContract &contract)
{
  const auto savedCaps = sourceCapabilities_;
  const auto savedPending = pendingContract_;
  const auto savedError = lastError_;
  const auto savedValid = sourceCapabilitiesValid_;

  sourceCapabilities_ = caps;
  sourceCapabilitiesValid_ = caps.count != 0;
  pendingContract_ = {};

  const auto ok = sourceCapabilitiesValid_ && chooseContract();
  contract = ok ? pendingContract_ : SinkContract{};
  if (ok)
  {
    contract.valid = true;
  }

  sourceCapabilities_ = savedCaps;
  sourceCapabilitiesValid_ = savedValid;
  pendingContract_ = savedPending;
  lastError_ = savedError;
  return ok;
}

bool SinkPolicy::isPpsRequestValid(const ProgrammableSupplyPdo &pdo,
                                   uint16_t voltageMv,
                                   uint16_t currentMa,
                                   uint16_t minCurrentMa)
{
  if (voltageMv < pdo.minVoltageMv ||
      voltageMv > pdo.maxVoltageMv ||
      currentMa < minCurrentMa ||
      currentMa > pdo.maxCurrentMa)
  {
    return false;
  }

  return (voltageMv % kPpsVoltageStepMv) == 0 &&
         (currentMa % kPpsCurrentStepMa) == 0;
}

bool SinkPolicy::requestPps(uint16_t voltageMv, uint16_t currentMa)
{
  if (state_ != Ready || serviceRequest_.type != Pd3ServiceNone)
  {
    setError(Busy);
    return false;
  }

  if (!isPpsContract())
  {
    setError(PpsNotActive);
    return false;
  }

  PpsSelection selection;
  selection.valid = true;
  selection.objectPosition = contract_.objectPosition;
  selection.rawPdo = contract_.rawPdo;
  selection.pdo = Protocol::parseProgrammableSupplyPdo(contract_.rawPdo);

  if (!preparePpsContract(selection,
                          voltageMv,
                          currentMa == 0 ? contract_.maximumCurrentMa : currentMa,
                          pendingContract_,
                          true))
  {
    setError(PpsRequestInvalid);
    return false;
  }

  requestKind_ = PpsUpdateRequest;
  setError(NoError);
  transitionTo(SendRequest);
  pushTrace(TracePpsUpdateRequest,
            NoError,
            pendingContract_.objectPosition,
            0,
            pendingContract_.voltageMv,
            pendingContract_.operatingCurrentMa);
  logContractSummary("queued PPS update", pendingContract_);
  return true;
}

bool SinkPolicy::requestStatus()
{
  return beginServiceRequest(Pd3ServiceStatus);
}

bool SinkPolicy::requestPpsStatus()
{
  if (!isPpsContract())
  {
    setError(PpsNotActive);
    return false;
  }

  return beginServiceRequest(Pd3ServicePpsStatus);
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
  allowPpsSelection_ = true;
  requestKind_ = NoRequest;
  protocolRevision_ = preferences_.specRevision;
  (void)phy_.setSpecRevision(protocolRevision_);
  clearServiceRequest();
  statusData_ = {};
  ppsStatusData_ = {};
  alert_ = {};
  alertValid_ = false;
}

void SinkPolicy::clearServiceRequest()
{
  serviceRequest_ = {};
}

void SinkPolicy::setProtocolRevision(SpecRevision revision)
{
  if (revision > Rev30)
  {
    revision = Rev30;
  }

  if (protocolRevision_ == revision)
  {
    return;
  }

  protocolRevision_ = revision;
  (void)phy_.setSpecRevision(revision);
}

void SinkPolicy::clearTrace()
{
  traceHead_ = 0;
  traceCount_ = 0;
  memset(trace_, 0, sizeof(trace_));
}

bool SinkPolicy::traceEvent(size_t index, SinkTraceEvent &event) const
{
  if (index >= traceCount_)
  {
    return false;
  }

  const auto oldest = (traceHead_ + kTraceCapacity - traceCount_) % kTraceCapacity;
  event = trace_[(oldest + index) % kTraceCapacity];
  return true;
}

void SinkPolicy::printTrace(Stream &stream) const
{
  stream.println(F("SinkPolicy trace:"));
  if (traceCount_ == 0)
  {
    stream.println(F("  (empty)"));
    return;
  }

  for (size_t index = 0; index < traceCount_; ++index)
  {
    SinkTraceEvent event;
    if (!traceEvent(index, event))
    {
      continue;
    }

    stream.printf("  [%lu] %s state=%s err=%s obj=%u aux=%u %umV %umA\n",
                  static_cast<unsigned long>(event.timestampMs),
                  traceEventName(event.type),
                  stateName(event.state),
                  errorName(event.error),
                  event.objectPosition,
                  event.countOrRetry,
                  event.voltageMv,
                  event.currentMa);
  }
}

void SinkPolicy::printPd3Summary(Stream &stream) const
{
  stream.println(F("PD 3.x summary:"));
  stream.printf("  protocol revision: %u\n", static_cast<unsigned>(protocolRevision_) + 1U);
  stream.printf("  last service: %s (%s)\n",
                serviceRequestName(lastServiceType_),
                serviceResultName(lastServiceResult_));

  if (statusData_.valid)
  {
    stream.printf("  status: input=0x%02X battery=0x%02X events=0x%02X power=0x%02X%s%s%s\n",
                  statusData_.presentInput,
                  statusData_.presentBatteryInput,
                  statusData_.eventFlags,
                  statusData_.powerStatus,
                  statusData_.powerLimited ? " power-limited" : "",
                  statusData_.sourceInputInvalid ? " source-input-invalid" : "",
                  statusData_.sourceInputCurrentLimitedByCable ? " cable-current-limit" : "");
  }
  else
  {
    stream.println(F("  status: none"));
  }

  if (ppsStatusData_.valid)
  {
    stream.printf("  pps status: %umV %umA flags=0x%02X omf=%u ptf=%u%s\n",
                  ppsStatusData_.outputVoltageMv,
                  ppsStatusData_.outputCurrentMa,
                  ppsStatusData_.rawFlags,
                  ppsStatusData_.operatingMode,
                  ppsStatusData_.ptf,
                  ppsStatusData_.currentLimited ? " current-limit" : "");
  }
  else
  {
    stream.println(F("  pps status: none"));
  }

  if (alertValid_)
  {
    stream.printf("  alert: fixed=0x%X hot=0x%X%s%s%s%s%s%s\n",
                  alert_.fixedBatteriesChanged,
                  alert_.hotSwappableBatteriesChanged,
                  alert_.batteryStatusChangeEvent ? " battery" : "",
                  alert_.ocpEvent ? " ocp" : "",
                  alert_.otpEvent ? " otp" : "",
                  alert_.operatingConditionChange ? " condition" : "",
                  alert_.sourceInputChange ? " input" : "",
                  alert_.ovpEvent ? " ovp" : "");
  }
  else
  {
    stream.println(F("  alert: none"));
  }
}

void SinkPolicy::enterErrorRecovery(SinkError error, bool sendHardReset)
{
  setError(error);
  pushTrace(TraceErrorRecoveryEnter, error);
  logRecovery(error, sendHardReset);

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
  if (!phy_.update())
  {
    setError(PhyFailure);
    return false;
  }

  return true;
}

bool SinkPolicy::handleReceivedMessage(const RxMessage &message)
{
  if (message.packetType == PacketSop)
  {
    setProtocolRevision(message.packet.header.specRevision);
  }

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

bool SinkPolicy::handleActiveStateTimeout(uint32_t now)
{
  if (deadlineMs_ == 0 || now < deadlineMs_)
  {
    return true;
  }

  switch (state_)
  {
  case WaitSourceCaps:
    pushTrace(TraceTimeout, lastError_ == NoPdResponse ? NoPdResponse : SourceCapsTimeout);
    logMessage("source capabilities timeout");
    return recoverOrRetrySourceCaps(lastError_ == NoPdResponse ? NoPdResponse : SourceCapsTimeout);

  case WaitAccept:
    pushTrace(TraceTimeout, AcceptTimeout);
    logMessage("accept timeout for %s", requestKindName(requestKind_));
    if (requestKind_ == PpsUpdateRequest)
    {
      return finishPpsUpdateFailure(PpsUpdateTimeout, "timeout waiting for Accept, keeping previous contract");
    }
    return recoverOrRetryRequest(AcceptTimeout);

  case WaitPsRdy:
    pushTrace(TraceTimeout, PsRdyTimeout);
    logMessage("ps_rdy timeout for %s", requestKindName(requestKind_));
    if (requestKind_ == PpsUpdateRequest)
    {
      return finishPpsUpdateFailure(PpsUpdateTimeout, "timeout waiting for PS_RDY, keeping previous contract");
    }
    return recoverOrRetryRequest(PsRdyTimeout);

  default:
    return true;
  }
}

bool SinkPolicy::handleServiceTimeout(uint32_t now)
{
  if (serviceRequest_.type == Pd3ServiceNone || serviceRequest_.deadlineMs == 0 || now < serviceRequest_.deadlineMs)
  {
    return true;
  }

  pushTrace(TraceServiceFailure, NoError, static_cast<uint8_t>(serviceRequest_.type));
  completeServiceRequest(Pd3ServiceResultTimeout, "timeout");
  return true;
}

bool SinkPolicy::handleDetach(const Status &status, uint32_t now)
{
  if (status.attached || status.vbusOk)
  {
    detachSinceMs_ = 0;
    return true;
  }

  if (state_ == Idle || state_ == Unattached || state_ == WaitAttach)
  {
    return true;
  }

  if (detachSinceMs_ == 0)
  {
    detachSinceMs_ = now;
    return true;
  }

  if (now - detachSinceMs_ < kDetachDebounceMs)
  {
    return true;
  }

  logMessage("detach detected, clearing negotiated state");
  pushTrace(TraceDetach);
  clearNegotiation();
  setError(Detached);
  transitionTo(Unattached);
  return true;
}

bool SinkPolicy::handleRx(const Status &status)
{
  if (status.rxEmpty)
  {
    return true;
  }

  RxMessage message;
  if (!protocol_.receiveMessage(message))
  {
    logMessage("protocol rx parse failed");
    enterErrorRecovery(ProtocolFailure, false);
    return false;
  }

  return handleReceivedMessage(message);
}

bool SinkPolicy::handleCapabilitySelectionFailure()
{
  enterErrorRecovery(NoMatchingPdo, true);
  return true;
}

bool SinkPolicy::handleRequestSendFailure()
{
  if (requestKind_ == PpsUpdateRequest)
  {
    return finishPpsUpdateFailure(RequestTransmitFailed, "PPS update transmit failed, keeping previous contract");
  }

  return recoverOrRetrySourceCaps(RequestTransmitFailed);
}

bool SinkPolicy::beginServiceRequest(Pd3ServiceRequestType type)
{
  if (state_ != Ready || requestKind_ != NoRequest || serviceRequest_.type != Pd3ServiceNone)
  {
    lastServiceType_ = type;
    lastServiceResult_ = Pd3ServiceResultBusy;
    setError(Busy);
    return false;
  }

  if (type == Pd3ServicePpsStatus && !isPpsContract())
  {
    setError(PpsNotActive);
    return false;
  }

  PdPacket packet{};
  if (!buildServiceRequestPacket(type, packet))
  {
    return false;
  }

  pushTrace(type == Pd3ServiceStatus ? TraceGetStatusSent : TraceGetPpsStatusSent);
  logMessage("tx %s", serviceRequestName(type));

  TxResult tx;
  if (!protocol_.transmitSop(packet, tx))
  {
    logMessage("tx %s failed build=%u flush=%u prep=%u write=%u start=%u",
               serviceRequestName(type),
               tx.frameBuilt,
               tx.flushed,
               tx.prepared,
               tx.written,
               tx.started);
    lastServiceType_ = type;
    lastServiceResult_ = Pd3ServiceResultNone;
    return false;
  }

  txMessageId_ = static_cast<uint8_t>((txMessageId_ + 1) & 0x07U);
  serviceRequest_.type = type;
  serviceRequest_.deadlineMs = millis() + kServiceTimeoutMs;
  lastServiceType_ = type;
  lastServiceResult_ = Pd3ServiceResultPending;
  return true;
}

bool SinkPolicy::buildServiceRequestPacket(Pd3ServiceRequestType type, PdPacket &packet) const
{
  packet = {};
  packet.header.extended = false;
  packet.header.dataObjectCount = 0;
  packet.header.messageId = txMessageId_ & 0x07U;
  packet.header.powerRole = false;
  packet.header.specRevision = protocolRevision_;
  packet.header.dataRole = false;
  packet.header.messageType = static_cast<uint8_t>(type == Pd3ServiceStatus ? CtrlGetStatus : CtrlGetPpsStatus);
  packet.header.isDataMessage = false;
  return true;
}

void SinkPolicy::completeServiceRequest(Pd3ServiceResult result, const char *reason)
{
  const auto activeType = serviceRequest_.type == Pd3ServiceNone ? lastServiceType_ : serviceRequest_.type;
  if (reason != nullptr)
  {
    logMessage("%s: %s", serviceRequestName(activeType), reason);
  }

  lastServiceType_ = activeType;
  lastServiceResult_ = result;
  clearServiceRequest();
}

bool SinkPolicy::recoverOrRetrySourceCaps(SinkError terminalError)
{
  if (shouldRetry())
  {
    ++retryCount_;
    transitionTo(WaitSourceCaps);
    pushTrace(TraceRetry, terminalError, 0, retryCount_);
    logMessage("retry source capabilities request (%u/%u)", retryCount_, kMaxRetries);
    if (!requestSourceCapabilities())
    {
      enterErrorRecovery(RequestTransmitFailed, true);
      return false;
    }
    return true;
  }

  enterErrorRecovery(terminalError, terminalError != NoPdResponse);
  return true;
}

bool SinkPolicy::recoverOrRetryRequest(SinkError terminalError)
{
  if (shouldRetry())
  {
    ++retryCount_;
    pushTrace(TraceRetry, terminalError, 0, retryCount_);
    logMessage("retry request path for %s (%u/%u)", requestKindName(requestKind_), retryCount_, kMaxRetries);
    transitionTo(SendRequest);
    return true;
  }

  enterErrorRecovery(terminalError, true);
  return true;
}

bool SinkPolicy::finishPpsUpdateFailure(SinkError error, const char *reason)
{
  logMessage("%s", reason);
  pushTrace(error == PpsUpdateTimeout ? TracePpsUpdateTimeout : TracePpsUpdateRejected,
            error,
            contract_.objectPosition,
            0,
            contract_.voltageMv,
            contract_.operatingCurrentMa);
  pendingContract_ = {};
  requestKind_ = NoRequest;
  setError(error);
  if (contract_.valid)
  {
    logContractSummary("active contract unchanged", contract_);
  }
  transitionTo(Ready);
  return true;
}

bool SinkPolicy::beginPpsFallback(const char *reason)
{
  logMessage("fallback: %s", reason);
  pushTrace(TraceFallbackToFixed);
  allowPpsSelection_ = false;
  pendingContract_ = {};
  requestKind_ = NoRequest;
  transitionTo(EvaluateCapabilities);
  return true;
}

void SinkPolicy::applyPendingContract()
{
  contract_ = pendingContract_;
  contract_.valid = true;
  retryCount_ = 0;
  pushTrace(TraceContractReady,
            NoError,
            contract_.objectPosition,
            0,
            contract_.voltageMv,
            contract_.operatingCurrentMa);

  if (requestKind_ == PpsUpdateRequest)
  {
    pushTrace(TracePpsUpdateApplied,
              NoError,
              contract_.objectPosition,
              0,
              contract_.voltageMv,
              contract_.operatingCurrentMa);
    logContractSummary("PPS update applied", contract_);
  }
  else
  {
    logContractSummary("negotiated contract", contract_);
  }

  setError(NoError);
  requestKind_ = NoRequest;
}

void SinkPolicy::logContractSummary(const char *prefix, const SinkContract &contract) const
{
  if (!contract.valid && contract.objectPosition == 0)
  {
    logMessage("%s: none", prefix);
    return;
  }

  if (contract.type == PpsContract)
  {
    logMessage("%s: PPS PDO%u %umV %umA (%lu mW), limits %u-%umV up to %umA",
               prefix,
               contract.objectPosition,
               contract.voltageMv,
               contract.operatingCurrentMa,
               static_cast<unsigned long>(contract.powerMw),
               contract.ppsMinVoltageMv,
               contract.ppsMaxVoltageMv,
               contract.ppsMaxCurrentMa);
    return;
  }

  logMessage("%s: fixed PDO%u %umV %umA (%lu mW)",
             prefix,
             contract.objectPosition,
             contract.voltageMv,
             contract.operatingCurrentMa,
             static_cast<unsigned long>(contract.powerMw));
}

void SinkPolicy::logRecovery(SinkError error, bool sendHardReset) const
{
  logMessage("recovery: error=%s hard-reset=%s state=%s request=%s",
             errorName(error),
             sendHardReset ? "yes" : "no",
             stateName(state_),
             requestKindName(requestKind_));
}

void SinkPolicy::pushTrace(SinkTraceEventType type,
                           SinkError error,
                           uint8_t objectPosition,
                           uint8_t countOrRetry,
                           uint16_t voltageMv,
                           uint16_t currentMa)
{
  trace_[traceHead_] = {
      .timestampMs = millis(),
      .type = type,
      .state = state_,
      .error = error,
      .objectPosition = objectPosition,
      .countOrRetry = countOrRetry,
      .voltageMv = voltageMv,
      .currentMa = currentMa,
  };
  traceHead_ = (traceHead_ + 1) % kTraceCapacity;
  if (traceCount_ < kTraceCapacity)
  {
    ++traceCount_;
  }
}

bool SinkPolicy::handleControlMessage(const PdPacket &packet)
{
  switch (Protocol::controlType(packet))
  {
  case CtrlAccept:
    logMessage("rx Accept");
    pushTrace(TraceAccept);
    if (state_ == WaitAccept)
    {
      transitionTo(WaitPsRdy);
    }
    break;

  case CtrlPsRdy:
    logMessage("rx PS_RDY");
    pushTrace(TracePsRdy);
    if (state_ == WaitPsRdy)
    {
      applyPendingContract();
      transitionTo(Ready);
    }
    break;

  case CtrlReject:
    logMessage("rx Reject");
    pushTrace(TraceReject);
    if (serviceRequest_.type != Pd3ServiceNone)
    {
      pushTrace(TraceServiceFailure, NoError, static_cast<uint8_t>(serviceRequest_.type));
      completeServiceRequest(Pd3ServiceResultNotSupported, "rejected");
      break;
    }
    if (requestKind_ == PpsUpdateRequest)
    {
      (void)finishPpsUpdateFailure(PpsUpdateRejected, "PPS update rejected, keeping previous contract");
      break;
    }

    if (requestKind_ == PpsNegotiationRequest && beginPpsFallback("initial PPS request rejected by source"))
    {
      break;
    }

    enterErrorRecovery(RequestRejected, false);
    break;

  case CtrlWait:
    logMessage("rx Wait");
    pushTrace(TraceWait);
    if (serviceRequest_.type != Pd3ServiceNone)
    {
      pushTrace(TraceServiceFailure, NoError, static_cast<uint8_t>(serviceRequest_.type));
      completeServiceRequest(Pd3ServiceResultBusy, "wait");
      break;
    }
    if (requestKind_ == PpsUpdateRequest)
    {
      (void)finishPpsUpdateFailure(RequestWait, "PPS update got Wait, keeping previous contract");
      break;
    }

    if (requestKind_ == PpsNegotiationRequest && beginPpsFallback("initial PPS request got Wait from source"))
    {
      break;
    }

    enterErrorRecovery(RequestWait, false);
    break;

  case CtrlNotSupported:
    logMessage("rx Not_Supported");
    if (serviceRequest_.type != Pd3ServiceNone)
    {
      pushTrace(TraceServiceFailure, NoError, static_cast<uint8_t>(serviceRequest_.type));
      completeServiceRequest(Pd3ServiceResultNotSupported, "not-supported");
    }
    break;

  case CtrlSoftReset:
    logMessage("rx Soft_Reset");
    pushTrace(TraceHardReset, HardResetRecovery);
    enterErrorRecovery(HardResetRecovery, true);
    break;

  default:
    break;
  }

  return true;
}

bool SinkPolicy::handleDataMessage(const PdPacket &packet)
{
  if (Protocol::isAlertMessage(packet))
  {
    alert_ = Protocol::parseAlertDataObject(packet.objects[0]);
    alertValid_ = true;
    pushTrace(TraceAlertReceived);
    logMessage("rx Alert ocp=%s otp=%s ovp=%s input=%s battery=%s",
               alert_.ocpEvent ? "yes" : "no",
               alert_.otpEvent ? "yes" : "no",
               alert_.ovpEvent ? "yes" : "no",
               alert_.sourceInputChange ? "yes" : "no",
               alert_.batteryStatusChangeEvent ? "yes" : "no");
    return true;
  }

  if (serviceRequest_.type == Pd3ServiceStatus && Protocol::isStatusMessage(packet))
  {
    if (!Protocol::extractStatusData(packet, statusData_))
    {
      pushTrace(TraceServiceFailure, NoError, static_cast<uint8_t>(serviceRequest_.type));
      completeServiceRequest(Pd3ServiceResultParseError, "status parse failed");
      return true;
    }

    pushTrace(TraceStatusReceived);
    completeServiceRequest(Pd3ServiceResultSuccess, "status received");
    return true;
  }

  if (serviceRequest_.type == Pd3ServicePpsStatus && Protocol::isPpsStatusMessage(packet))
  {
    if (!Protocol::extractPpsStatusData(packet, ppsStatusData_))
    {
      pushTrace(TraceServiceFailure, NoError, static_cast<uint8_t>(serviceRequest_.type));
      completeServiceRequest(Pd3ServiceResultParseError, "PPS status parse failed");
      return true;
    }

    pushTrace(TracePpsStatusReceived);
    completeServiceRequest(Pd3ServiceResultSuccess, "PPS status received");
    return true;
  }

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
  pushTrace(TraceSourceCaps, NoError, 0, sourceCapabilities_.count);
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
  pushTrace(TraceRequestSent, NoError, 0, retryCount_);
  TxResult tx;
  if (!protocol_.transmitSop(packet, tx))
  {
    logMessage("tx failed build=%u flush=%u prep=%u write=%u start=%u",
               tx.frameBuilt,
               tx.flushed,
               tx.prepared,
               tx.written,
               tx.started);
    return false;
  }
  logMessage("tx diagnostic size=%u start=%s status1=0x%02X control0=0x%02X switches1=0x%02X control3=0x%02X",
             static_cast<unsigned>(tx.frameSize),
             tx.usedTxOnToken ? "fifo-token" : "control0",
             tx.after.status1,
             tx.after.control0,
             tx.after.switches1,
             tx.after.control3);

  txMessageId_ = static_cast<uint8_t>((txMessageId_ + 1) & 0x07U);
  deadlineMs_ = millis() + kSourceCapsTimeoutMs;
  return true;
}

bool SinkPolicy::chooseContract()
{
  pendingContract_ = {};
  requestKind_ = NoRequest;

  if (allowPpsSelection_ && preferences_.supply == PreferPps)
  {
    const auto pps = selectPpsApdo();
    if (pps.valid)
    {
      if (!preparePpsContract(pps, pps.voltageMv, pps.currentMa, pendingContract_, false))
      {
        logMessage("fallback: matching PPS APDO found but normalized request is invalid");
      }
      else
      {
        requestKind_ = PpsNegotiationRequest;
        pendingContract_.valid = true;
        pushTrace(TraceSelectPps,
                  NoError,
                  pendingContract_.objectPosition,
                  0,
                  pendingContract_.voltageMv,
                  pendingContract_.operatingCurrentMa);
        logContractSummary("selected contract", pendingContract_);
        return true;
      }
    }
    else
    {
      logMessage("fallback: PreferPps requested but no matching PPS APDO was advertised");
    }
  }

  const auto fixed = selectFixedPdo();
  if (!fixed.valid)
  {
    logMessage("no matching fixed PDO");
    setError(NoMatchingPdo);
    return false;
  }

  if (!prepareFixedContract(fixed, pendingContract_))
  {
    setError(NoMatchingPdo);
    return false;
  }

  requestKind_ = FixedNegotiationRequest;
  pendingContract_.valid = true;
  pushTrace(TraceSelectFixed,
            NoError,
            pendingContract_.objectPosition,
            0,
            pendingContract_.voltageMv,
            pendingContract_.operatingCurrentMa);
  logContractSummary("selected contract", pendingContract_);
  return true;
}

bool SinkPolicy::prepareFixedContract(const FixedSelection &selection, SinkContract &contract) const
{
  if (!selection.valid)
  {
    return false;
  }

  contract = {};
  contract.type = FixedContract;
  contract.objectPosition = selection.objectPosition;
  contract.rawPdo = selection.rawPdo;
  contract.voltageMv = selection.pdo.voltageMv;
  contract.operatingCurrentMa = preferences_.preferredCurrentMa == 0 ? selection.pdo.currentMa : min(preferences_.preferredCurrentMa, selection.pdo.currentMa);
  contract.maximumCurrentMa = selection.pdo.currentMa;
  contract.powerMw = static_cast<uint32_t>(contract.voltageMv) * static_cast<uint32_t>(contract.operatingCurrentMa) / 1000U;

  FixedRequestDataObject rdo;
  rdo.objectPosition = selection.objectPosition;
  rdo.operatingCurrentMa = contract.operatingCurrentMa;
  rdo.maximumCurrentMa = selection.pdo.currentMa;
  rdo.usbCommunicationsCapable = true;
  contract.rawRdo = Protocol::makeFixedRequest(rdo);
  return true;
}

bool SinkPolicy::preparePpsContract(const PpsSelection &selection,
                                    uint16_t voltageMv,
                                    uint16_t currentMa,
                                    SinkContract &contract,
                                    bool strict) const
{
  if (!selection.valid)
  {
    return false;
  }

  if (currentMa == 0)
  {
    currentMa = selection.pdo.maxCurrentMa;
  }

  if (strict)
  {
    if (!isPpsRequestValid(selection.pdo, voltageMv, currentMa, preferences_.minCurrentMa))
    {
      return false;
    }
  }
  else
  {
    const auto normalizedVoltage = static_cast<uint16_t>(voltageMv - (voltageMv % kPpsVoltageStepMv));
    const auto normalizedCurrent = static_cast<uint16_t>(currentMa - (currentMa % kPpsCurrentStepMa));
    voltageMv = max(selection.pdo.minVoltageMv, min(selection.pdo.maxVoltageMv, normalizedVoltage));
    currentMa = max(preferences_.minCurrentMa, min(selection.pdo.maxCurrentMa, normalizedCurrent));
  }

  if (voltageMv < selection.pdo.minVoltageMv ||
      voltageMv > selection.pdo.maxVoltageMv ||
      currentMa < preferences_.minCurrentMa ||
      currentMa > selection.pdo.maxCurrentMa)
  {
    return false;
  }

  contract = {};
  contract.type = PpsContract;
  contract.objectPosition = selection.objectPosition;
  contract.rawPdo = selection.rawPdo;
  contract.voltageMv = voltageMv;
  contract.operatingCurrentMa = currentMa;
  contract.maximumCurrentMa = selection.pdo.maxCurrentMa;
  contract.powerMw = static_cast<uint32_t>(voltageMv) * static_cast<uint32_t>(currentMa) / 1000U;
  contract.ppsMinVoltageMv = selection.pdo.minVoltageMv;
  contract.ppsMaxVoltageMv = selection.pdo.maxVoltageMv;
  contract.ppsMaxCurrentMa = selection.pdo.maxCurrentMa;

  PpsRequestDataObject rdo;
  rdo.objectPosition = selection.objectPosition;
  rdo.outputVoltageMv = voltageMv;
  rdo.operatingCurrentMa = currentMa;
  rdo.usbCommunicationsCapable = true;
  contract.rawRdo = Protocol::makePpsRequest(rdo);
  return true;
}

bool SinkPolicy::sendRequest()
{
  PdPacket packet{};
  if (!buildRequestPacket(packet))
  {
    return false;
  }

  pushTrace(TraceRequestSent,
            NoError,
            pendingContract_.objectPosition,
            0,
            pendingContract_.voltageMv,
            pendingContract_.operatingCurrentMa);
  logContractSummary("tx Request", pendingContract_);
  TxResult tx;
  if (!protocol_.transmitSop(packet, tx))
  {
    logMessage("tx failed build=%u flush=%u prep=%u write=%u start=%u",
               tx.frameBuilt,
               tx.flushed,
               tx.prepared,
               tx.written,
               tx.started);
    return false;
  }
  logMessage("tx diagnostic size=%u start=%s status1=0x%02X control0=0x%02X switches1=0x%02X control3=0x%02X",
             static_cast<unsigned>(tx.frameSize),
             tx.usedTxOnToken ? "fifo-token" : "control0",
             tx.after.status1,
             tx.after.control0,
             tx.after.switches1,
             tx.after.control3);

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
  packet.header.specRevision = protocolRevision_;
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
  packet.header.specRevision = protocolRevision_;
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

    if (!best.valid || isBetterFixedChoice(candidate, best))
    {
      best = candidate;
    }
  }

  return best;
}

SinkPolicy::PpsSelection SinkPolicy::selectPpsApdo() const
{
  PpsSelection best{};

  for (uint8_t index = 0; index < sourceCapabilities_.count; ++index)
  {
    const auto rawPdo = sourceCapabilities_.raw[index];
    if (Protocol::pdoType(rawPdo) != Augmented || (((rawPdo >> 28) & 0x03U) != 0))
    {
      continue;
    }

    const auto pdo = Protocol::parseProgrammableSupplyPdo(rawPdo);
    const auto minVoltage = max(pdo.minVoltageMv, preferences_.minVoltageMv);
    const auto maxVoltage = min(pdo.maxVoltageMv, preferences_.maxVoltageMv);
    if (minVoltage > maxVoltage || pdo.maxCurrentMa < preferences_.minCurrentMa)
    {
      continue;
    }

    uint16_t voltageMv = maxVoltage;
    if (preferences_.preferredVoltageMv != 0)
    {
      voltageMv = min(max(preferences_.preferredVoltageMv, minVoltage), maxVoltage);
    }

    auto currentMa = pdo.maxCurrentMa;
    if (preferences_.preferredCurrentMa != 0)
    {
      currentMa = min(preferences_.preferredCurrentMa, pdo.maxCurrentMa);
    }
    if (currentMa < preferences_.minCurrentMa)
    {
      continue;
    }

    const auto powerMw = static_cast<uint32_t>(voltageMv) * static_cast<uint32_t>(currentMa) / 1000U;
    if (powerMw < preferences_.minPowerMw)
    {
      continue;
    }

    PpsSelection candidate;
    candidate.valid = true;
    candidate.objectPosition = static_cast<uint8_t>(index + 1);
    candidate.rawPdo = rawPdo;
    candidate.pdo = pdo;
    candidate.voltageMv = voltageMv;
    candidate.currentMa = currentMa;
    candidate.powerMw = powerMw;

    if (!best.valid || isBetterPpsChoice(candidate, best, preferences_.preference))
    {
      best = candidate;
    }
  }

  return best;
}

bool SinkPolicy::isBetterFixedChoice(const FixedSelection &candidate, const FixedSelection &current) const
{
  if (preferences_.preferredVoltageMv != 0)
  {
    const auto candidateDelta = abs(static_cast<int>(candidate.pdo.voltageMv) - static_cast<int>(preferences_.preferredVoltageMv));
    const auto currentDelta = abs(static_cast<int>(current.pdo.voltageMv) - static_cast<int>(preferences_.preferredVoltageMv));
    if (candidateDelta != currentDelta)
    {
      return candidateDelta < currentDelta;
    }
  }

  switch (preferences_.preference)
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

bool SinkPolicy::isBetterPpsChoice(const PpsSelection &candidate, const PpsSelection &current, PowerPreference preference)
{
  switch (preference)
  {
  case PreferMaxVoltage:
    if (candidate.voltageMv != current.voltageMv)
    {
      return candidate.voltageMv > current.voltageMv;
    }
    if (candidate.powerMw != current.powerMw)
    {
      return candidate.powerMw > current.powerMw;
    }
    return candidate.currentMa > current.currentMa;

  case PreferMaxCurrent:
    if (candidate.currentMa != current.currentMa)
    {
      return candidate.currentMa > current.currentMa;
    }
    if (candidate.powerMw != current.powerMw)
    {
      return candidate.powerMw > current.powerMw;
    }
    return candidate.voltageMv > current.voltageMv;

  case PreferMaxPower:
    if (candidate.powerMw != current.powerMw)
    {
      return candidate.powerMw > current.powerMw;
    }
    if (candidate.voltageMv != current.voltageMv)
    {
      return candidate.voltageMv > current.voltageMv;
    }
    return candidate.currentMa > current.currentMa;
  }

  return false;
}

const char *SinkPolicy::requestKindName(RequestKind kind)
{
  switch (kind)
  {
  case NoRequest:
    return "none";
  case FixedNegotiationRequest:
    return "fixed-negotiation";
  case PpsNegotiationRequest:
    return "pps-negotiation";
  case PpsUpdateRequest:
    return "pps-update";
  }

  return "unknown";
}

const char *SinkPolicy::serviceRequestName(Pd3ServiceRequestType type)
{
  switch (type)
  {
  case Pd3ServiceNone:
    return "none";
  case Pd3ServiceStatus:
    return "Get_Status";
  case Pd3ServicePpsStatus:
    return "Get_PPS_Status";
  }

  return "unknown";
}

const char *SinkPolicy::serviceResultName(Pd3ServiceResult result)
{
  switch (result)
  {
  case Pd3ServiceResultNone:
    return "none";
  case Pd3ServiceResultPending:
    return "pending";
  case Pd3ServiceResultSuccess:
    return "success";
  case Pd3ServiceResultNotSupported:
    return "not-supported";
  case Pd3ServiceResultBusy:
    return "busy";
  case Pd3ServiceResultTimeout:
    return "timeout";
  case Pd3ServiceResultParseError:
    return "parse-error";
  }

  return "unknown";
}

const char *SinkPolicy::traceEventName(SinkTraceEventType type)
{
  switch (type)
  {
  case TraceNone:
    return "None";
  case TraceAttach:
    return "Attach";
  case TraceDetach:
    return "Detach";
  case TraceSourceCaps:
    return "SourceCaps";
  case TraceSelectFixed:
    return "SelectFixed";
  case TraceSelectPps:
    return "SelectPps";
  case TraceFallbackToFixed:
    return "FallbackFixed";
  case TraceRequestSent:
    return "RequestSent";
  case TraceAccept:
    return "Accept";
  case TraceReject:
    return "Reject";
  case TraceWait:
    return "Wait";
  case TracePsRdy:
    return "PsRdy";
  case TraceContractReady:
    return "ContractReady";
  case TracePpsUpdateRequest:
    return "PpsUpdateReq";
  case TracePpsUpdateApplied:
    return "PpsUpdateApplied";
  case TracePpsUpdateRejected:
    return "PpsUpdateRejected";
  case TracePpsUpdateTimeout:
    return "PpsUpdateTimeout";
  case TraceHardReset:
    return "HardReset";
  case TraceTimeout:
    return "Timeout";
  case TraceRetry:
    return "Retry";
  case TraceErrorRecoveryEnter:
    return "RecoveryEnter";
  case TraceErrorRecoveryExit:
    return "RecoveryExit";
  case TraceGetStatusSent:
    return "GetStatus";
  case TraceStatusReceived:
    return "StatusRx";
  case TraceGetPpsStatusSent:
    return "GetPpsStatus";
  case TracePpsStatusReceived:
    return "PpsStatusRx";
  case TraceAlertReceived:
    return "AlertRx";
  case TraceServiceFailure:
    return "ServiceFail";
  }

  return "Unknown";
}

void SinkPolicy::logMessage(const char *format, ...) const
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
