// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef RESET_CAUSE_H
#define RESET_CAUSE_H

#include <stdint.h>


/// @file reset_cause.h
/// @brief Why the RT last reset, in a bit layout that is the same on every
///        STM32 family. Shared by the RT (which records it) and the BC (which
///        reads it with GET_RESET_CAUSE).
/// @details
/// Every STM32 records the source of its last reset in RCC flags, but the
/// register (RCC->CSR on most families, RCC->RSR on H5/H7), the bit positions,
/// and the set of flags all differ. The generated init_rt() reads them once at
/// boot through the HAL (`__HAL_RCC_GET_FLAG(RCC_FLAG_...)`), mapping each flag
/// the family defines onto the bits below, then clears them
/// (`__HAL_RCC_CLEAR_RESET_FLAGS()`) so the next boot sees only the next reset.
/// A bit whose source the chip does not record is simply never set:
///   - kPowerOn: PORRST (F0/F1/F2/F4/F7/L0/L1/H7) or PWRRST (G0/C0, which also
///     covers brown-out). L4/G4/U5/WB/H5 have no power-on flag: a power-on
///     shows up as kBrownOut there.
///   - kBrownOut: BORRST (F2/F4/F7/L4/G4/U5/WB/H5/H7). On F4/F7/H7 a power-on
///     sets it too, alongside kPowerOn.
///   - kOptionBytes: OBLRST, option-byte reload (F0/L0/L4/G0/G4/U5/WB/C0).
///   - kFirewall: FWRST (L0/L4).
///   - the rest exist on every family (IWDG1RST / WWDG1RST / LPWR1RST on H7).
///
/// Several bits are usually set at once: a power-on also sets the brown-out
/// and pin flags, and on most parts every internal reset (watchdog, software)
/// also pulses the NRST pin and so sets kPin. primary() picks the most
/// specific one.
///
/// All software resets look alike: the BC's SOFT_RESET, the communication
/// watchdog, and user code calling HAL_NVIC_SystemReset() all report
/// kSoftware. A HardFault does not reset the MCU by itself; with the IWDG
/// enabled it ends in an IWDG reset.
class ResetCause {
    public:

    static constexpr uint32_t kPowerOn     = 1u << 0;   ///< Power-on reset.
    static constexpr uint32_t kBrownOut    = 1u << 1;   ///< Brown-out reset (see above).
    static constexpr uint32_t kPin         = 1u << 2;   ///< NRST pin (reset button / debugger).
    static constexpr uint32_t kSoftware    = 1u << 3;   ///< NVIC_SystemReset().
    static constexpr uint32_t kIwdg        = 1u << 4;   ///< Independent watchdog.
    static constexpr uint32_t kWwdg        = 1u << 5;   ///< Window watchdog.
    static constexpr uint32_t kLowPower    = 1u << 6;   ///< Illegal Stop/Standby entry.
    static constexpr uint32_t kOptionBytes = 1u << 7;   ///< Option-byte reload.
    static constexpr uint32_t kFirewall    = 1u << 8;   ///< Firewall violation.

    /// @brief Every defined bit.
    static constexpr uint32_t kAll = (1u << 9) - 1u;

    /// @brief Response length of GET_RESET_CAUSE: one uint32 (little-endian).
    static constexpr uint32_t kRespBytes = 4u;

    /// @brief The single most specific cause among @p flags, or 0 if none is
    ///        set. Order: power-on, brown-out, IWDG, WWDG, low-power, firewall,
    ///        option bytes, software, pin. The pin comes last because internal
    ///        resets also set it; on its own it means the NRST pin was pulled.
    static constexpr uint32_t primary(uint32_t flags)
    {
        return (flags & kPowerOn)     ? kPowerOn
             : (flags & kBrownOut)    ? kBrownOut
             : (flags & kIwdg)        ? kIwdg
             : (flags & kWwdg)        ? kWwdg
             : (flags & kLowPower)    ? kLowPower
             : (flags & kFirewall)    ? kFirewall
             : (flags & kOptionBytes) ? kOptionBytes
             : (flags & kSoftware)    ? kSoftware
             : (flags & kPin)         ? kPin
             : 0u;
    }

    /// @brief Short name of a single cause bit, "none" for 0, or "unknown" for
    ///        anything else (several bits, or an undefined one).
    static const char* name(uint32_t cause)
    {
        switch (cause) {
            case 0u:           return "none";
            case kPowerOn:     return "power-on";
            case kBrownOut:    return "brown-out";
            case kPin:         return "pin";
            case kSoftware:    return "software";
            case kIwdg:        return "IWDG";
            case kWwdg:        return "WWDG";
            case kLowPower:    return "low-power";
            case kOptionBytes: return "option-bytes";
            case kFirewall:    return "firewall";
            default:           return "unknown";
        }
    }
};


#endif // RESET_CAUSE_H
