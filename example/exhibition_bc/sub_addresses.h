// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef SUB_ADDRESSES_H
#define SUB_ADDRESSES_H

#include <stdint.h>

/// @file sub_addresses.h
/// @brief Named sub-addresses assigned for this project.
/// @details Auto-generated from the device set. `System` is always 1;
///          peripheral sub-addresses (2..31) are assigned deterministically.

enum class SubAddress : uint8_t {
    System = 1,
    AdcHadc1Ch1 = 2,
    AdcHadc1Ch11 = 3,
    AdcHadc1Ch8 = 4,
    AdcHadc1Ch9 = 5,
    AdcHadc2Ch14 = 6,
    AdcHadc2Ch15 = 7,
    CanHcan1 = 8,
    DacHdacCh1 = 9,
    GpioInBankA = 10,
    GpioInBankB = 11,
    GpioInBankD = 12,
    GpioInBankE = 13,
    GpioOutBankC = 14,
    GpioOutBankD = 15,
    GpioOutBankE = 16,
    PwmHtim3Ch1 = 17,
    PwmHtim3Ch2 = 18,
    Rtc = 19,
    SpiHspi1 = 20,
    UartHuart2 = 21,
};

#endif // SUB_ADDRESSES_H
