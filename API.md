# PipPD API

Этот файл описывает актуальный публичный API `PipPD`, который сейчас есть в коде проекта.

## Требования к компиляции (PlatformIO)

`PipPD` использует C++17.

Для PlatformIO добавьте в `platformio.ini`:

```ini
build_unflags = -std=gnu++11
build_flags = -std=gnu++17
```

---

# 1. Подключение

Основной include:

```cpp
#include <PipPD.h>
```

Совместимость со старым include пока тоже оставлена:

```cpp
#include <FUSB302.h>
```

---

# 2. Базовые типы

Публичные типы:

- `PipPD`
- `PipPDConfig`
- `PipPDStatus`
- `PipPDInterrupts`
- `PipPDDeviceId`
- `PipPDMode`
- `PipPDPowerRole`
- `PipPDCCLine`
- `PipPDSourceCurrent`
- `PipPDSinkCurrent`

Для плавного перехода сохранены alias-имена:

- `FUSB302`
- `FUSB302Config`
- `FUSB302Status`
- `FUSB302Interrupts`
- `FUSB302DeviceId`

---

# 3. Инициализация

Полный пример:

```cpp
PipPD pd;

PipPDConfig config;
config.wire = &Wire;
config.i2cAddress = 0x22;
config.interruptPin = 4;
config.mode = PipPDMode::Sink;
config.sourceCurrent = PipPDSourceCurrent::UsbDefault;
config.enableVbusMonitoring = true;
config.enableAutoCrc = false;
config.enableSopPrime = false;
config.enableSopDoublePrime = false;

pd.begin(config);
```

Минимальный пример:

```cpp
PipPD pd;
pd.begin();
```

Что важно:

- `wire` по умолчанию это `&Wire`
- `i2cAddress` по умолчанию `0x22`
- `interruptPin=-1` значит работа без линии `INT_N`
- `mode` по умолчанию `PipPDMode::Sink`
- библиотека сама читает `Device ID` и поднимает базовую конфигурацию чипа

---

# 4. Runtime API

## 4.1. Жизненный цикл

```cpp
pd.begin(config);
pd.reset();
pd.update();
```

- `begin(...)` инициализирует чип и стартует Type-C detection
- `reset()` делает software reset FUSB302 и заново поднимает runtime
- `update()` обновляет interrupts/status и attach state

## 4.2. Type-C detect

```cpp
pd.restartDetection();
pd.stopDetection();
pd.setMode(PipPDMode::Sink);
pd.setSourceCurrent(PipPDSourceCurrent::TypeC1_5A);
```

- `restartDetection()` заново запускает toggle-state чипа
- `stopDetection()` останавливает detection и сбрасывает attach runtime
- `setMode(...)` переключает `Sink`, `Source` или `DualRole`
- `setSourceCurrent(...)` меняет advertised source current

## 4.3. Состояние

```cpp
pd.online();
pd.attached();
pd.hasInterrupt();
pd.vbusPresent();

pd.mode();
pd.powerRole();
pd.orientation();
pd.sinkCurrent();

pd.deviceId();
pd.status();
pd.lastInterrupts();
```

- `status()` возвращает весь текущий runtime snapshot
- `deviceId()` возвращает распарсенный `Device ID`
- `lastInterrupts()` возвращает последний считанный snapshot interrupt-регистров

## 4.4. Interrupt API

```cpp
PipPDInterrupts irq;
pd.readInterrupts(irq);
pd.clearInterrupts();
```

- `readInterrupts(...)` читает `Interrupt`, `InterruptA`, `InterruptB`
- `clearInterrupts()` делает чтение и тем самым сбрасывает latched interrupts внутри чипа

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

Что важно:

- это low-level слой вокруг PD PHY
- здесь пока нет высокого packet/message API
- `writeTxFifo(...)` и `readRxFifo(...)` работают с сырыми байтами

## 4.6. Измерения comparator/MDAC

```cpp
bool high = false;
pd.measureCC(PipPDCCLine::CC1, 20, high);
pd.measureVBUS(30, high);
```

- `measureCC(...)` вручную переключает измерение на `CC1` или `CC2`
- `measureVBUS(...)` использует VBUS measurement path
- `mdac` передается как raw threshold value регистра `MEASURE`

---

# 5. Структуры данных

## 5.1. `PipPDDeviceId`

```cpp
auto id = pd.deviceId();
id.raw;
id.version;
id.product;
id.revision;
```

## 5.2. `PipPDStatus`

Основные поля:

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

## 5.3. `PipPDInterrupts`

Raw-поля:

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

---

# 6. Текущий scope

Что уже есть:

- init/reset
- autonomous Type-C detection
- orientation detect `CC1/CC2`
- `VBUS` и `BC_LVL`
- interrupt snapshot API
- FIFO helpers
- hard reset trigger
- manual CC/VBUS comparator measurements

Что пока не сделано:

- packet builder для PD сообщений
- RX parser PD пакетов
- полноценный policy engine
- полный source path с VCONN/accessory logic
