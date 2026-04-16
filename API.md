# PipPD API

This document describes the current public API of `PipPD`.

The goal is accuracy over marketing. PipPD is not a full USB-PD stack. It is a compact FUSB302-oriented library with a clean split between PHY access, packet encoding, and sink policy.

## Build

PipPD uses C++17.

For PlatformIO:

```ini
build_unflags = -std=gnu++11
build_flags = -std=gnu++17
```

## Architecture

The library is split into three layers:

- `PipPD`: FUSB302 PHY / register / FIFO / CC / VBUS handling
- `Protocol`: USB-PD packet encoding, parsing, TX frame building, and RX decoding
- `SinkPolicy`: sink-side negotiation, retries, timeouts, PPS selection, fallback, and recovery

Important boundaries:

- `PipPD` does not implement high-level negotiation policy
- `Protocol` does not know about contract selection or recovery policy
- `SinkPolicy` works through `PipPD + Protocol` and does not reach into FUSB302 registers directly

## Public Types

Main classes:

- `PipPD`
- `Protocol`
- `SinkPolicy`

Core config and state:

- `Config`
- `Status`
- `Interrupts`
- `DebugRegisters`
- `ThresholdScan`
- `DeviceId`

PHY enums:

- `Mode`
- `CCLine`
- `Current`
- `TransmitStart`

Protocol types:

- `MessageHeader`
- `PdPacket`
- `RxMessage`
- `TxResult`
- `SourceCapabilities`
- `FixedSupplyPdo`
- `ProgrammableSupplyPdo`
- `FixedRequestDataObject`
- `PpsRequestDataObject`

Sink policy types:

- `SinkPreferences`
- `SinkContract`
- `SinkContractType`
- `SinkState`
- `SinkError`
- `SupplyPreference`
- `PowerPreference`

## PipPD

### Basic setup

```cpp
#include <PipPD.h>

PipPD pd;

Config config;
config.wire = &Wire;
config.i2cAddress = 0x22;
config.interruptPin = 4;
config.mode = Sink;
config.sourceCurrent = UsbDefault;
config.enableInternalPullDowns = true;
config.transmitStart = StartWithControl0;

pd.begin(config);
```

### `Config`

Fields:

- `wire`
- `i2cAddress`
- `interruptPin`
- `mode`
- `sourceCurrent`
- `enableInternalPullDowns`
- `enableVbusMonitoring`
- `enableSopPrime`
- `enableSopDoublePrime`
- `enableAutoCrc`
- `transmitStart`

Notes:

- `enableInternalPullDowns = true` uses FUSB302 internal sink pull-downs on CC1/CC2
- Set `enableInternalPullDowns = false` only if the board already provides the sink pull-down network externally
- `StartWithControl0` starts TX with `CONTROL0.TX_START`
- `StartWithFifoToken` starts TX with the `TXON` FIFO token

### Lifecycle

```cpp
pd.begin(config);
pd.reset();
pd.update();
```

### Type-C runtime helpers

```cpp
pd.restartDetection();
pd.stopDetection();
pd.setMode(Sink);
pd.setSourceCurrent(Current1A5);
```

### Status access

```cpp
pd.online();
pd.attached();
pd.hasInterrupt();
pd.vbusPresent();

pd.mode();
pd.role();
pd.orientation();
pd.sinkCurrent();

pd.deviceId();
pd.status();
pd.lastInterrupts();
```

### FIFO / PHY helpers

```cpp
pd.flushRxFifo();
pd.flushTxFifo();
pd.enableAutoCrc(true);
pd.prepareTransmit();
pd.sendHardReset();
pd.writeTxFifo(data, size);
pd.readRxFifo(data, size);
pd.startTransmit();
```

### Debug and measurement helpers

```cpp
DebugRegisters debug;
pd.readDebugRegisters(debug);

bool high = false;
pd.measureCC(CC1, 20, high);
pd.measureVBUS(30, high);

ThresholdScan scan;
pd.scanCC(CC1, scan);
pd.scanVBUS(scan);
```

## Protocol

### Basic setup

```cpp
#include <Protocol.h>

Protocol protocol(pd);
```

### Responsibilities

- encode/decode `MessageHeader`
- build/parse `PdPacket`
- classify control and data messages
- encode/decode fixed PDOs
- encode/decode PPS APDOs
- encode/decode fixed RDOs
- encode/decode PPS RDOs
- build TX frames for SOP messages
- receive and decode PD messages from FUSB302 RX FIFO
- extract `SourceCapabilities`

### Example usage

```cpp
uint32_t rawPdo = Protocol::makeFixedSourcePdo(fixedPdo);
auto parsedFixed = Protocol::parseFixedSourcePdo(rawPdo);

uint32_t rawApdo = Protocol::makeProgrammableSupplyPdo(ppsApdo);
auto parsedPps = Protocol::parseProgrammableSupplyPdo(rawApdo);

uint32_t rawRdo = Protocol::makePpsRequest(ppsRequest);
auto parsedRdo = Protocol::parsePpsRequest(rawRdo);
```

### RX

```cpp
RxMessage message;
if (protocol.receiveMessage(message)) {
  if (Protocol::isSourceCapabilities(message.packet)) {
    SourceCapabilities caps;
    Protocol::extractSourceCapabilities(message.packet, caps);
  }
}
```

### TX

```cpp
PdPacket packet{};
packet.header.isDataMessage = false;
packet.header.messageType = CtrlGetSourceCap;

protocol.transmitSop(packet);
```

### `TxResult`

`TxResult` exposes step-by-step TX diagnostics:

- `payloadBuilt`
- `frameBuilt`
- `flushed`
- `prepared`
- `written`
- `started`
- `debugRead`
- `ok`
- `usedTxOnToken`
- `frameSize`
- `after`

## SinkPolicy

### Basic setup

```cpp
#include <SinkPolicy.h>

PipPD pd;
Protocol protocol(pd);
SinkPolicy sinkPolicy(pd, protocol);

SinkPreferences preferences;
preferences.minVoltageMv = 5000;
preferences.maxVoltageMv = 20000;
preferences.preferredVoltageMv = 9000;
preferences.minCurrentMa = 500;
preferences.preferredCurrentMa = 2000;
preferences.supply = PreferPps;
preferences.preference = PreferMaxPower;

sinkPolicy.setLogStream(&Serial);
sinkPolicy.begin(preferences);
```

In `loop()`:

```cpp
sinkPolicy.update();

if (sinkPolicy.hasContract()) {
  const auto& contract = sinkPolicy.contract();
}
```

### Main API

- `begin(...)`
- `configure(...)`
- `setLogStream(...)`
- `update()`
- `evaluateSourceCapabilities(...)`
- `requestPps(...)`
- `isPpsRequestValid(...)`
- `state()`
- `contract()`
- `hasContract()`
- `isPpsContract()`
- `lastError()`
- `preferences()`
- `sourceCapabilities()`
- `retryCount()`
- `clearTrace()`
- `traceCount()`
- `traceCapacity()`
- `traceEvent(...)`
- `printTrace(...)`

### State machine

States:

- `Idle`
- `Unattached`
- `WaitAttach`
- `WaitSourceCaps`
- `EvaluateCapabilities`
- `SendRequest`
- `WaitAccept`
- `WaitPsRdy`
- `Ready`
- `ErrorRecovery`

### Current behavior

`SinkPolicy` currently supports:

- attach wait
- `Source_Capabilities` receive and decode
- fixed PDO selection
- PPS APDO selection
- explicit `PreferPps -> fixed` fallback
- `Request -> Accept -> PS_RDY -> Ready`
- retries and timeouts
- detach recovery
- hard-reset recovery
- dynamic PPS updates on top of an active PPS contract

## PPS behavior

### Enabling `PreferPps`

```cpp
SinkPreferences preferences;
preferences.supply = PreferPps;
preferences.preferredVoltageMv = 9000;
preferences.preferredCurrentMa = 2000;
```

When `preferences.supply == PreferPps`, `SinkPolicy`:

1. Tries to find a matching PPS APDO
2. Validates and normalizes the requested PPS voltage/current
3. Builds a PPS request if valid
4. Falls back to a fixed PDO if no suitable PPS APDO is available

### How to tell whether the contract is PPS

```cpp
if (sinkPolicy.isPpsContract()) {
  const auto& contract = sinkPolicy.contract();
}
```

Or check:

```cpp
if (sinkPolicy.contract().type == PpsContract) {
}
```

### Dynamic PPS update

```cpp
if (sinkPolicy.isPpsContract()) {
  const bool queued = sinkPolicy.requestPps(8000, 1500);
}
```

Rules:

- works only from `Ready`
- works only when the active contract is actually PPS
- the request must stay within the active APDO limits
- the request must use valid PPS steps:
  - voltage step = `20 mV`
  - current step = `50 mA`

### PPS fallback / reject / timeout behavior

Initial PPS negotiation:

- if no suitable PPS APDO exists, `SinkPolicy` falls back to fixed PDO selection
- if the initial PPS request is rejected or answered with `Wait`, `SinkPolicy` falls back to the fixed path

Active PPS update:

- if `requestPps(...)` is invalid, it returns `false` and `lastError()` becomes `PpsRequestInvalid`
- if a PPS update is rejected, the old contract stays active and `lastError()` becomes `PpsUpdateRejected`
- if a PPS update gets `Wait`, the old contract stays active and `lastError()` becomes `RequestWait`
- if a PPS update times out on `Accept` or `PS_RDY`, the old contract stays active and `lastError()` becomes `PpsUpdateTimeout`

### Trace / history usage

`SinkPolicy` keeps a compact fixed-size ring buffer of policy events.

Stored events include:

- attach / detach
- `Source_Capabilities` received
- fixed PDO or PPS APDO selection
- request sent
- `Accept` / `Reject` / `Wait` / `PS_RDY`
- contract ready
- PPS update request / apply / reject / timeout
- hard reset
- timeout
- retry
- `PreferPps -> fixed` fallback
- error recovery enter / exit

API:

```cpp
sinkPolicy.clearTrace();

SinkTraceEvent event;
if (sinkPolicy.traceEvent(0, event)) {
}

sinkPolicy.printTrace(Serial);
```

Notes:

- trace is policy-level history, not a full packet capture
- the buffer is fixed-size and uses no dynamic allocation
- use it to inspect the last negotiation/recovery decisions during bring-up

## Data Structures

### `SinkPreferences`

Fields:

- `minVoltageMv`
- `maxVoltageMv`
- `preferredVoltageMv`
- `minCurrentMa`
- `preferredCurrentMa`
- `minPowerMw`
- `supply`
- `preference`

Meaning:

- `preferredVoltageMv` is the target voltage for fixed and PPS selection
- `preferredCurrentMa` is the preferred operating current
- `supply = FixedOnly` disables PPS selection
- `supply = PreferPps` tries PPS first and may fall back to fixed

### `SinkContract`

Fields:

- `valid`
- `type`
- `objectPosition`
- `rawPdo`
- `rawRdo`
- `voltageMv`
- `operatingCurrentMa`
- `maximumCurrentMa`
- `powerMw`
- `ppsMinVoltageMv`
- `ppsMaxVoltageMv`
- `ppsMaxCurrentMa`

Meaning:

- `type` is `FixedContract` or `PpsContract`
- for fixed contracts, PPS fields remain zero
- for PPS contracts, the active APDO limits are exposed explicitly

### `SinkError`

Important values:

- `NoError`
- `PhyFailure`
- `ProtocolFailure`
- `SourceCapsTimeout`
- `InvalidSourceCaps`
- `NoMatchingPdo`
- `RequestTransmitFailed`
- `Busy`
- `NoPdResponse`
- `AcceptTimeout`
- `RequestRejected`
- `RequestWait`
- `PsRdyTimeout`
- `PpsNotActive`
- `PpsRequestInvalid`
- `PpsUpdateRejected`
- `PpsUpdateTimeout`
- `HardResetRecovery`
- `Detached`
- `RetryLimitReached`

Practical meaning:

- `NoPdResponse`: the source advertised Type-C current but did not answer PD messages
- `PpsNotActive`: `requestPps(...)` was called when the active contract is not PPS
- `PpsRequestInvalid`: requested PPS voltage/current is outside the active APDO or uses invalid PPS step sizes
- `PpsUpdateRejected`: the source rejected a PPS update while keeping the previous contract active

## Typical Failure Scenarios

- empty or malformed `Source_Capabilities`: `evaluateSourceCapabilities(...)` fails, or runtime negotiation enters recovery with `InvalidSourceCaps`
- unsupported PDO set only: selection fails with `NoMatchingPdo`
- request sent but `Accept` never arrives: `AcceptTimeout`
- `Accept` arrives but `PS_RDY` never arrives: `PsRdyTimeout`
- initial PPS request rejected or answered with `Wait`: policy falls back to fixed PDO selection
- active PPS update rejected, answered with `Wait`, or timed out: previous contract remains active

## Fallback Semantics

- `PreferPps` tries PPS selection first
- if no suitable PPS APDO exists, policy falls back to fixed PDO selection
- if the initial PPS request is rejected or answered with `Wait`, policy falls back to fixed PDO selection
- active PPS update failures do not clear the current contract; they keep the previous contract and surface the reason through `lastError()`

## Supported Today

- FUSB302 PHY/core support
- PD protocol TX/RX
- `Source_Capabilities` decode
- fixed PDO negotiation
- PPS APDO negotiation
- `PreferPps -> fixed PDO` fallback
- active PPS voltage/current update
- retries, timeouts, and recovery
- debug register dump

## Not Supported Yet

- PPS Status messages
- source mode policy
- DRP policy
- event system
- packet trace/history buffer
- richer high-level profile layer
- a full USB-PD stack beyond the current sink negotiation path
