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
- `Config`
- `Status`
- `Interrupts`
- `ThresholdScan`
- `DeviceId`
- `Mode`
- `CCLine`
- `Current`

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
