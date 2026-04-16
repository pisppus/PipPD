#pragma once

#include <Arduino.h>

namespace pippd_detail::reg
{

    constexpr uint8_t kDeviceId = 0x01;
    constexpr uint8_t kSwitches0 = 0x02;
    constexpr uint8_t kSwitches1 = 0x03;
    constexpr uint8_t kMeasure = 0x04;
    constexpr uint8_t kControl0 = 0x06;
    constexpr uint8_t kControl1 = 0x07;
    constexpr uint8_t kControl2 = 0x08;
    constexpr uint8_t kControl3 = 0x09;
    constexpr uint8_t kMask = 0x0A;
    constexpr uint8_t kPower = 0x0B;
    constexpr uint8_t kReset = 0x0C;
    constexpr uint8_t kMaskA = 0x0E;
    constexpr uint8_t kMaskB = 0x0F;
    constexpr uint8_t kControl4 = 0x10;
    constexpr uint8_t kStatus0A = 0x3C;
    constexpr uint8_t kStatus1A = 0x3D;
    constexpr uint8_t kInterruptA = 0x3E;
    constexpr uint8_t kInterruptB = 0x3F;
    constexpr uint8_t kStatus0 = 0x40;
    constexpr uint8_t kStatus1 = 0x41;
    constexpr uint8_t kInterrupt = 0x42;
    constexpr uint8_t kFifo = 0x43;

    constexpr uint8_t kPowerAll = 0x0F;
    constexpr uint8_t kResetSwRes = 0x01;

    constexpr uint8_t kSwitches0PuEn2 = 0x80;
    constexpr uint8_t kSwitches0PuEn1 = 0x40;
    constexpr uint8_t kSwitches0MeasureCc2 = 0x08;
    constexpr uint8_t kSwitches0MeasureCc1 = 0x04;
    constexpr uint8_t kSwitches0Pdwn2 = 0x02;
    constexpr uint8_t kSwitches0Pdwn1 = 0x01;

    constexpr uint8_t kSwitches1PowerRole = 0x80;
    constexpr uint8_t kSwitches1SpecRevShift = 5;
    constexpr uint8_t kSwitches1SpecRevMask = 0x60;
    constexpr uint8_t kSwitches1DataRole = 0x10;
    constexpr uint8_t kSwitches1AutoCrc = 0x04;
    constexpr uint8_t kSwitches1TxCc2 = 0x02;
    constexpr uint8_t kSwitches1TxCc1 = 0x01;

    constexpr uint8_t kMeasureVbus = 0x40;
    constexpr uint8_t kMeasureMdacMask = 0x3F;

    constexpr uint8_t kControl0TxFlush = 0x40;
    constexpr uint8_t kControl0HostCurrentShift = 2;
    constexpr uint8_t kControl0TxStart = 0x01;

    constexpr uint8_t kControl1RxFlush = 0x04;
    constexpr uint8_t kControl1EnSop2 = 0x02;
    constexpr uint8_t kControl1EnSop1 = 0x01;

    constexpr uint8_t kControl2SavePwr40ms = 0x40;
    constexpr uint8_t kControl2ModeShift = 1;
    constexpr uint8_t kControl2Toggle = 0x01;

    constexpr uint8_t kControl3SendHardReset = 0x40;
    constexpr uint8_t kControl3RetriesShift = 1;
    constexpr uint8_t kControl3AutoRetry = 0x01;

    constexpr uint8_t kStatus0VbusOk = 0x80;
    constexpr uint8_t kStatus0Activity = 0x40;
    constexpr uint8_t kStatus0Comp = 0x20;
    constexpr uint8_t kStatus0CrcChk = 0x10;
    constexpr uint8_t kStatus0Alert = 0x08;
    constexpr uint8_t kStatus0Wake = 0x04;
    constexpr uint8_t kStatus0BcLevelMask = 0x03;

    constexpr uint8_t kStatus1RxEmpty = 0x20;
    constexpr uint8_t kStatus1RxFull = 0x10;
    constexpr uint8_t kStatus1TxEmpty = 0x08;
    constexpr uint8_t kStatus1TxFull = 0x04;
    constexpr uint8_t kStatus1OverTemp = 0x02;
    constexpr uint8_t kStatus1Ocp = 0x01;

    constexpr uint8_t kStatus1AToggleMask = 0x38;
    constexpr uint8_t kStatus1AToggleShift = 3;

    constexpr uint8_t kInterruptMainVbusOk = 0x80;
    constexpr uint8_t kInterruptMainActivity = 0x40;
    constexpr uint8_t kInterruptMainCompChanged = 0x20;
    constexpr uint8_t kInterruptMainCrcChecked = 0x10;
    constexpr uint8_t kInterruptMainAlert = 0x08;
    constexpr uint8_t kInterruptMainWake = 0x04;
    constexpr uint8_t kInterruptMainCollision = 0x02;
    constexpr uint8_t kInterruptMainBcLevel = 0x01;

    constexpr uint8_t kInterruptAOcpTemp = 0x80;
    constexpr uint8_t kInterruptAToggleDone = 0x40;
    constexpr uint8_t kInterruptASoftFail = 0x20;
    constexpr uint8_t kInterruptARetryFail = 0x10;
    constexpr uint8_t kInterruptAHardSent = 0x08;
    constexpr uint8_t kInterruptATxSent = 0x04;
    constexpr uint8_t kInterruptASoftReset = 0x02;
    constexpr uint8_t kInterruptAHardReset = 0x01;

    constexpr uint8_t kInterruptBGoodCrcSent = 0x01;

    constexpr uint8_t kTokenTxOn = 0xA1;
    constexpr uint8_t kTokenSync1 = 0x12;
    constexpr uint8_t kTokenSync2 = 0x13;
    constexpr uint8_t kTokenSync3 = 0x1B;
    constexpr uint8_t kTokenReset1 = 0x15;
    constexpr uint8_t kTokenReset2 = 0x16;
    constexpr uint8_t kTokenJamCrc = 0xFF;
    constexpr uint8_t kTokenEop = 0x14;
    constexpr uint8_t kTokenTxOff = 0xFE;

    constexpr uint8_t packSymToken(uint8_t byteCount)
    {
      return static_cast<uint8_t>(0x80 | (byteCount & 0x1F));
    }

}
