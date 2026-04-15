# PipPD API

Этот файл описывает текущий публичный API библиотеки `PipPD`.
Описание здесь должно совпадать с реальным кодом, без легаси-имен и без старых fallback-слоев.

## Сборка

Библиотека использует C++17.

Для PlatformIO:

```ini
build_unflags = -std=gnu++11
build_flags = -std=gnu++17
```

# 1. Подключение

```cpp
#include <PipPD.h>
```

# 2. Публичные типы

Основные типы:

- `PipPD`
- `Protocol`
- `SinkPolicy`
- `Config`
- `Status`
- `Interrupts`
- `ThresholdScan`
- `DeviceId`
- `Mode`
- `CCLine`
- `Current`
- `MessageHeader`
- `PdPacket`
- `RxMessage`
- `SourceCapabilities`
- `FixedSupplyPdo`
- `ProgrammableSupplyPdo`
- `FixedRequestDataObject`
- `PpsRequestDataObject`
- `SinkPreferences`
- `SinkContract`
- `SinkState`
- `SinkError`
- `SupplyPreference`
- `PowerPreference`

Плоские enum-значения:

- `DualRole`
- `Source`
- `Sink`
- `None`
- `CC1`
- `CC2`
- `UnknownCurrent`
- `NoCurrent`
- `UsbDefault`
- `Current1A5`
- `Current3A0`

# 3. Инициализация

Базовый пример:

```cpp
PipPD pd;

Config config;
config.wire = &Wire;
config.i2cAddress = 0x22;
config.interruptPin = 4;
config.mode = Sink;
config.sourceCurrent = UsbDefault;

pd.begin(config);
```

Значения по умолчанию:

- `wire = &Wire`
- `i2cAddress = 0x22`
- `interruptPin = -1`
- `mode = Sink`
- `sourceCurrent = UsbDefault`
- `enableVbusMonitoring = true`
- `enableSopPrime = false`
- `enableSopDoublePrime = false`
- `enableAutoCrc = false`

# 4. Методы класса `PipPD`

## 4.1. Жизненный цикл

```cpp
pd.begin(config);
pd.reset();
pd.update();
```

- `begin(...)` читает `Device ID`, настраивает регистры и запускает базовый runtime
- `reset()` делает software reset чипа и заново поднимает библиотеку
- `update()` обновляет interrupts/status и attach state

## 4.2. Type-C detect

```cpp
pd.restartDetection();
pd.stopDetection();
pd.setMode(Sink);
pd.setSourceCurrent(Current1A5);
```

- `restartDetection()` заново запускает toggle detection
- `stopDetection()` останавливает detection и сбрасывает attach-runtime
- `setMode(...)` задает желаемый режим `Sink`, `Source`, `DualRole`
- `setSourceCurrent(...)` меняет advertised source current

## 4.3. Чтение состояния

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

Что возвращают:

- `online()` библиотека успешно инициализировала чип
- `attached()` на текущий момент есть attach
- `hasInterrupt()` линия `INT_N` активна
- `vbusPresent()` в статусе выставлен `VBUSOK`
- `mode()` текущий режим runtime
- `role()` текущая определенная роль. Это `std::optional<Mode>`:
  - `Sink` или `Source`, если роль уже определена
  - пусто, если attach еще не определен
- `orientation()` текущая линия `CC1/CC2`
- `sinkCurrent()` уровень тока, считанный через `BC_LVL`
- `deviceId()` распарсенный `Device ID`
- `status()` полный снимок runtime состояния
- `lastInterrupts()` последний считанный снимок interrupt-регистров

## 4.4. Interrupt API

```cpp
Interrupts irq;
pd.readInterrupts(irq);
pd.clearInterrupts();
```

- `readInterrupts(...)` читает `Interrupt`, `InterruptA`, `InterruptB`
- `clearInterrupts()` делает такое же чтение, но без сохранения во внешний объект

## 4.5. FIFO и PHY helpers

```cpp
pd.flushRxFifo();
pd.flushTxFifo();
pd.enableAutoCrc(true);
pd.sendHardReset();
pd.writeTxFifo(data, size);
pd.readRxFifo(data, size);
pd.startTransmit();
```

Это low-level слой вокруг PHY/FIFO.
Здесь пока нет готового packet/message API.

## 4.6. Ручные измерения comparator/MDAC

Точечные измерения:

```cpp
bool high = false;
pd.measureCC(CC1, 20, high);
pd.measureVBUS(30, high);
```

Сканирование диапазона порога:

```cpp
ThresholdScan scan;
pd.scanCC(CC1, scan);
pd.scanVBUS(scan);
```

Это полезно для диагностики платы и для понимания, почему один конкретный `mdac` дал `high` или `low`.

## 4.7. Protocol layer

`Protocol` это отдельный слой поверх `PipPD`.
Он не лезет в policy/state machine и не раздувает low-level core, а занимается только PD packet/message уровнем.

Базовое использование:

```cpp
PipPD pd;
Protocol protocol(pd);
```

TX:

```cpp
PdPacket packet;
packet.header.messageType = DataRequest;
packet.header.dataObjectCount = 1;
packet.objects[0] = Protocol::makeFixedRequest(rdo);

protocol.transmitSop(packet);
```

RX:

```cpp
RxMessage message;
if (protocol.receiveMessage(message)) {
  if (Protocol::isControlMessage(message.packet)) {
    // control message
  }

  if (Protocol::isSourceCapabilities(message.packet)) {
    SourceCapabilities caps;
    Protocol::extractSourceCapabilities(message.packet, caps);
  }
}
```

Что уже есть в `Protocol`:

- encode/decode `MessageHeader`
- typed decode `controlType(...)` / `dataType(...)`
- builder/parser `PdPacket`
- encode/decode fixed PDO
- encode/decode PPS APDO
- encode/decode fixed RDO
- encode/decode PPS RDO
- TX frame builder для `SOP`
- RX message read из FIFO с decode header/object count/CRC
- helper-ы `isControlMessage(...)`, `isDataMessage(...)`, `isSourceCapabilities(...)`
- extract raw source capability list в `SourceCapabilities`

Что важно:

- `PipPD` по-прежнему остается low-level PHY core
- `Protocol` не скрывает raw packet-механику
- слой еще не является policy engine

## 4.8. SinkPolicy layer

`SinkPolicy` это отдельный negotiation layer поверх `PipPD + Protocol`.
Он не лезет в регистры напрямую и не занимается packet parsing внутри себя.

Базовое использование:

```cpp
PipPD pd;
Protocol protocol(pd);
SinkPolicy sinkPolicy(pd, protocol);

SinkPreferences preferences;
preferences.minVoltageMv = 5000;
preferences.maxVoltageMv = 20000;
preferences.minCurrentMa = 500;
preferences.preference = PreferMaxPower;
preferences.supply = FixedOnly;

sinkPolicy.setLogStream(&Serial);
sinkPolicy.begin(preferences);
```

В `loop()`:

```cpp
sinkPolicy.update();

if (sinkPolicy.hasContract()) {
  const auto &contract = sinkPolicy.contract();
}
```

Основной API:

- `begin(...)`
- `configure(...)`
- `setLogStream(...)`
- `update()`
- `state()`
- `contract()`
- `hasContract()`
- `lastError()`
- `preferences()`
- `sourceCapabilities()`
- `retryCount()`

Текущая state machine:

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

Что уже делает `SinkPolicy`:

- ожидает attach
- запрашивает и принимает `Source_Capabilities`
- выбирает лучший fixed PDO по заданным критериям
- отправляет `Request`
- ждет `Accept` и `PS_RDY`
- формирует активный contract
- обрабатывает detach
- делает timeout/retry
- уходит в hard reset recovery

Что он пока не делает:

- PPS negotiation
- dynamic PPS voltage changes
- source mode
- DRP

# 5. Структуры данных

## 5.1. `DeviceId`

Поля:

- `raw`
- `version`
- `product`
- `revision`

## 5.2. `Interrupts`

Raw-регистры:

- `main`
- `a`
- `b`

Decoded flags:

- `vbusOk`
- `activity`
- `compChanged`
- `crcChecked`
- `alert`
- `wake`
- `collision`
- `bcLevelChanged`
- `ocpOrTemp`
- `toggleDone`
- `softFail`
- `retryFail`
- `hardResetSent`
- `txSent`
- `softResetReceived`
- `hardResetReceived`
- `goodCrcSent`

## 5.3. `ThresholdScan`

Поля:

- `valid`
- `alwaysLow`
- `alwaysHigh`
- `transitioned`
- `lastHighMdac`
- `firstLowMdac`

Смысл:

- `alwaysLow` означает, что comparator был low на всем диапазоне сканирования
- `alwaysHigh` означает, что comparator был high на всем диапазоне сканирования
- `transitioned` означает, что в процессе sweep найден переход из high в low
- `lastHighMdac` это последний порог, на котором comparator еще был high
- `firstLowMdac` это первый порог, на котором comparator стал low

## 5.4. `Status`

Поля верхнего уровня:

- `attached`
- `toggleRunning`
- `audioAccessory`
- `vbusOk`
- `activity`
- `comparatorHigh`
- `crcChecked`
- `alert`
- `wake`
- `rxEmpty`
- `rxFull`
- `txEmpty`
- `txFull`
- `overCurrent`
- `overTemperature`
- `mode`
- `role`
- `cc`
- `sinkCurrent`
- `bcLevel`

Raw-регистры, которые тоже сохраняются:

- `status0`
- `status1`
- `status1a`
- `toggleCode`

Это нужно для отладки и верификации реального поведения чипа на плате.

## 5.5. `MessageHeader`

Поля:

- `extended`
- `dataObjectCount`
- `messageId`
- `powerRole`
- `specRevision`
- `dataRole`
- `messageType`
- `isDataMessage`

`messageType` хранит raw 5-bit type code.
Для typed decode нужно использовать `Protocol::controlType(...)` и `Protocol::dataType(...)`.

## 5.6. `PdPacket`

Поля:

- `header`
- `objects[7]`

Это минимальный packet container без policy-логики.

## 5.7. `RxMessage`

Поля:

- `packetType`
- `packet`
- `rawToken`
- `crc`
- `crcChecked`

Это полный снимок одного входящего PD message, считанного из RX FIFO.

## 5.8. `SourceCapabilities`

Поля:

- `raw[7]`
- `count`

Это уже выделенный список PDO/APDO из `Source_Capabilities`.
Он сохраняет raw-объекты, а конкретный PDO можно разобрать через `Protocol::pdoType(...)`,
`Protocol::parseFixedSourcePdo(...)` и `Protocol::parseProgrammableSupplyPdo(...)`.

## 5.9. `SinkPreferences`

Поля:

- `minVoltageMv`
- `maxVoltageMv`
- `minCurrentMa`
- `minPowerMw`
- `supply`
- `preference`

`preference` определяет, как выбирать лучший fixed PDO:

- `PreferMaxPower`
- `PreferMaxVoltage`
- `PreferMaxCurrent`

`supply` уже закладывает расширение под следующий PPS этап:

- `FixedOnly`
- `PreferPps`

Сейчас `SinkPolicy` реально выбирает только fixed PDO, но API уже готов к добавлению PPS пути без перелома слоя.

## 5.10. `SinkContract`

Поля:

- `valid`
- `pps`
- `objectPosition`
- `rawPdo`
- `rawRdo`
- `voltageMv`
- `operatingCurrentMa`
- `maximumCurrentMa`
- `powerMw`

Это итоговый активный sink contract после `Accept + PS_RDY`.

## 5.11. `SinkState`

Состояния:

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

## 5.12. `SinkError`

Основные ошибки:

- `NoError`
- `PhyFailure`
- `ProtocolFailure`
- `SourceCapsTimeout`
- `InvalidSourceCaps`
- `NoMatchingPdo`
- `RequestTransmitFailed`
- `AcceptTimeout`
- `RequestRejected`
- `RequestWait`
- `PsRdyTimeout`
- `HardResetRecovery`
- `Detached`

Дополнительно для текущего этапа:

- SinkPolicy уже закрывает fixed PDO negotiation path
- следующий шаг для этого слоя: PPS negotiation и dynamic voltage changes
- richer packet trace/debug нужно добавлять уже поверх готового policy flow, а не вместо него

# 6. Что уже реализовано

- init/reset
- autonomous Type-C detection
- attach/orientation detect
- `VBUS` и `BC_LVL`
- interrupt snapshot API
- FIFO helpers
- hard reset trigger
- ручные `CC/VBUS` измерения
- sweep-скан порогов для `CC/VBUS`
- сохранение raw status bytes в runtime status

# 7. Что еще не реализовано

- builder PD-пакетов
- parser входящих PD-пакетов
- message-level API
- policy engine
- полноценный source path с VCONN/accessory handling
