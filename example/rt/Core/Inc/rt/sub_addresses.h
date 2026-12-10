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
    AdcHadc2Ch14 = 3,
    CanHcan1 = 4,
    DacHdacCh1 = 5,
    GpioInBankA = 6,
    GpioInBankB = 7,
    GpioInBankD = 8,
    GpioInBankE = 9,
    GpioOutBankC = 10,
    GpioOutBankD = 11,
    GpioOutBankE = 12,
    PwmHtim3Ch1 = 13,
    PwmHtim3Ch2 = 14,
    Rtc = 15,
    SpiHspi1 = 16,
    UartHuart2 = 17,
};

#endif // SUB_ADDRESSES_H
