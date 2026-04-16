# PipPD

PipPD is a compact Arduino/PlatformIO library for building USB Type-C sink-side PD flows around the FUSB302/FUSB302B.

It is not a full USB-PD stack. The project is intentionally narrower: a clean FUSB302 PHY layer, a protocol layer for USB-PD packets, and a sink policy layer that already handles fixed PDO negotiation, PPS selection, fallback, retries, timeouts, and recovery.

## Architecture

- `PipPD`: low-level FUSB302 access, CC detection, VBUS sensing, FIFO helpers, debug register snapshots
- `Protocol`: PD header/object encode/decode, SOP TX frame construction, RX parsing, PDO/RDO helpers
- `SinkPolicy`: sink negotiation state machine, fixed/PPS contract selection, `PreferPps -> fixed` fallback, dynamic PPS updates, retry/timeout/recovery logic

This split is deliberate:

- `PipPD` does not decide contracts
- `Protocol` does not implement negotiation policy
- `SinkPolicy` does not touch FUSB302 registers directly

## Supported Today

- fixed PDO negotiation
- PPS APDO selection
- explicit `PreferPps -> fixed` fallback
- dynamic PPS update on an active PPS contract
- retries, timeouts, detach recovery, and hard-reset recovery
- low-level TX diagnostics and register dumps for board bring-up

## Not Supported Yet

- PPS Status messages
- source-mode policy
- DRP policy
- richer packet trace/history
- higher-level profile abstraction layer

## Quick Start

1. Connect FUSB302 to I2C and the USB-C CC pins.
2. Create `PipPD`, `Protocol`, and `SinkPolicy`.
3. Configure `SinkPreferences`.
4. Call `sinkPolicy.update()` in `loop()`.
5. Read the active contract with `sinkPolicy.contract()`.

For PlatformIO, enable C++17:

```ini
build_unflags = -std=gnu++11
build_flags = -std=gnu++17
```

## Minimal Example

```cpp
#include <Arduino.h>
#include <Wire.h>

#include <PipPD.h>
#include <Protocol.h>
#include <SinkPolicy.h>

PipPD pd;
Protocol protocol(pd);
SinkPolicy sinkPolicy(pd, protocol);

void setup() {
  Serial.begin(115200);
  Wire.begin(8, 9);
  Wire.setClock(400000);

  Config config;
  config.wire = &Wire;
  config.i2cAddress = 0x22;
  config.interruptPin = 4;
  config.mode = Sink;
  config.enableAutoCrc = true;

  SinkPreferences preferences;
  preferences.minVoltageMv = 5000;
  preferences.maxVoltageMv = 20000;
  preferences.preferredVoltageMv = 9000;
  preferences.minCurrentMa = 500;
  preferences.preferredCurrentMa = 2000;
  preferences.supply = PreferPps;
  preferences.preference = PreferMaxPower;

  pd.begin(config);
  sinkPolicy.setLogStream(&Serial);
  sinkPolicy.begin(preferences);
}

void loop() {
  if (!sinkPolicy.update()) {
    Serial.println("SinkPolicy update failed");
    delay(200);
    return;
  }

  if (sinkPolicy.hasContract()) {
    const auto& contract = sinkPolicy.contract();
    Serial.printf("Contract: %umV %umA\n",
                  contract.voltageMv,
                  contract.operatingCurrentMa);
  }

  delay(20);
}
```

## Examples

The repository includes focused examples:

- `examples/BasicFixedSink`: fixed PDO negotiation only
- `examples/PreferPpsFallback`: PPS-first policy with explicit fixed fallback
- `examples/PpsDynamicUpdate`: active PPS contract followed by a dynamic PPS update
- `examples/SinkDiagnostics`: board bring-up and debug-oriented logging

The current `src/main.cpp` is kept as a diagnostic example for the local PlatformIO project.

## Debugging Notes

`SinkPolicy` logging is designed for board bring-up on Arduino/ESP targets:

- negotiated contract logs show fixed vs PPS, PDO position, voltage/current, and PPS limits
- fallback logs explain why `PreferPps` moved back to fixed PDO selection
- active PPS update logs show what was requested, what was accepted, and when the previous contract was kept
- recovery logs show detach, timeout, retry, and entry into `ErrorRecovery`

For hardware-level debugging, `PipPD` also exposes:

- interrupt snapshots
- debug register dumps
- manual CC/VBUS comparator reads
- threshold scans
- per-step TX diagnostics via `TxResult`

`SinkPolicy` also keeps a compact in-memory trace ring buffer for policy-level history:

- fixed-size ring buffer
- no dynamic allocation
- stores attach/detach, source caps, selected contract, request/Accept/Reject/Wait/PS_RDY, PPS update outcomes, retries, timeouts, fallback, and recovery entry/exit

Use it like this:

```cpp
sinkPolicy.printTrace(Serial);
```

This is meant to complement the live log, not replace it. The trace is useful when bring-up logs are noisy and you need the last few policy decisions in order.

## Typical Failure Scenarios

- `NoPdResponse`: the port attached as Type-C, but the source did not answer PD traffic
- `NoMatchingPdo`: `Source_Capabilities` were received, but none satisfied the current `SinkPreferences`
- `AcceptTimeout`: the request was sent, but `Accept` never arrived
- `PsRdyTimeout`: `Accept` arrived, but `PS_RDY` never followed
- `PpsUpdateRejected` / `RequestWait` / `PpsUpdateTimeout`: an active PPS update failed and the previous PPS contract was kept

## Fallback Semantics

- With `PreferPps`, `SinkPolicy` tries PPS first
- If no suitable PPS APDO exists, it falls back to fixed PDO selection
- If the initial PPS request is rejected or answered with `Wait`, it falls back to fixed PDO selection
- If an active PPS update fails, it does not fall back to fixed automatically; the current contract stays active unless detach/hard-reset/recovery clears negotiation

## Reading Trace During Bring-Up

For FUSB302 bring-up, the most useful trace sequence is usually:

1. `Attach`
2. `SourceCaps`
3. `SelectFixed` or `SelectPps`
4. `RequestSent`
5. `Accept`
6. `PsRdy`
7. `ContractReady`

If the sequence instead ends with `Timeout`, `Retry`, `FallbackFixed`, or `RecoveryEnter`, you immediately know whether the problem is negotiation policy, source behavior, or the low-level TX/RX path.

## Project Positioning

PipPD should be read as a serious, growing embedded library with a clear architecture for Arduino/ESP plus FUSB302.

It is not claiming to be:

- a complete USB-PD stack
- a TCPM clone
- a finished multi-role USB-C policy manager

It is already useful for:

- real sink bring-up
- fixed and PPS sink negotiation
- low-level PD debugging on custom hardware

## Roadmap

Near-term logical work after the current polish stage:

- richer RX/TX trace history without turning the library into a logging framework
- PPS Status support
- more polished public examples and board-specific notes
- stronger tests around negotiation edge cases

Longer-term work, if the project grows in that direction:

- source-mode policy
- DRP policy
- higher-level profile helpers above the current sink negotiation path

## Documentation

- API reference: [API.md](API.md)
- Local PlatformIO diagnostic example: [src/main.cpp](src/main.cpp)
