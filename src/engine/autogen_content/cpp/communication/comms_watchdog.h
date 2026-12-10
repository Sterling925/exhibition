// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef COMMS_WATCHDOG_H
#define COMMS_WATCHDOG_H

#include <stdint.h>


/// @file comms_watchdog.h
/// @brief Communication watchdog: detects a BC that has gone silent.
/// @details
/// The BC arms the watchdog with COMMS_WATCHDOG_ENABLE(limit_ms) and from then
/// on must send some traffic -- any valid command -- at least once every
/// `limit_ms`. If it goes silent for longer (BC process ended, cable pulled,
/// link lost), expired() turns true and the RT resets itself so its
/// peripherals return to their power-on defaults instead of holding the last
/// commanded state. COMMS_WATCHDOG_DISABLE ends the requirement.
///
/// This object only holds the armed limit and answers "has the BC been silent
/// too long?". The time of the last bus activity is tracked by the
/// RemoteTerminal (see RemoteTerminal::last_activity_ms()), and the reset
/// itself is performed by the RT main loop, which polls expired() after every
/// RemoteTerminal::tick(). Keeping it a standalone object, like FaultCounter,
/// avoids coupling the system handler (which arms it) to the scheduler (which
/// supplies the activity time).
///
/// The state lives in RAM, so a reset always comes back with the watchdog
/// disabled.
class CommsWatchdog {
    public:

    /// @brief Command payload length of COMMS_WATCHDOG_ENABLE:
    ///        [opcode, uint32 limit_ms (LE)].
    static constexpr uint32_t kEnableCmdBytes = 5u;

    /// @brief Smallest accepted limit. Twice the per-frame timeout
    ///        (kFrameTimeoutMs, 50 ms), so a frame lost to one timeout and
    ///        resent by the BC's automatic retry cannot trip the watchdog.
    static constexpr uint32_t kMinLimitMs = 100u;

    /// @brief Largest accepted limit (~24.8 days). Keeps the elapsed-time
    ///        comparison far from the 32-bit millisecond counter wrap.
    static constexpr uint32_t kMaxLimitMs = 0x7FFFFFFFu;

    /// @brief True if @p limit_ms is within [kMinLimitMs, kMaxLimitMs].
    static constexpr bool limit_valid(uint32_t limit_ms)
    {
        return limit_ms >= kMinLimitMs && limit_ms <= kMaxLimitMs;
    }

    /// @brief Arm (or re-arm with a new limit) the watchdog.
    /// @return false, leaving the current state unchanged, if @p limit_ms is
    ///         out of range (see limit_valid()).
    bool enable(uint32_t limit_ms)
    {
        if (!limit_valid(limit_ms)) {
            return false;
        }
        m_limit_ms = limit_ms;
        return true;
    }

    /// @brief Disarm the watchdog. Safe to call when already disabled.
    void disable() { m_limit_ms = 0u; }

    /// @brief True while armed.
    bool enabled() const { return m_limit_ms != 0u; }

    /// @brief The armed limit in milliseconds, or 0 when disabled.
    uint32_t limit_ms() const { return m_limit_ms; }

    /// @brief True if armed and more than limit_ms() has passed since the
    ///        last bus activity.
    /// @param now_ms Current millisecond tick (same clock as @p last_activity_ms).
    /// @param last_activity_ms Tick of the most recent bus activity. Unsigned
    ///        subtraction keeps the elapsed time correct across a counter wrap.
    bool expired(uint32_t now_ms, uint32_t last_activity_ms) const
    {
        return enabled() && (now_ms - last_activity_ms) > m_limit_ms;
    }

    private:

    uint32_t m_limit_ms = 0u;   ///< 0 = disabled.
};


#endif // COMMS_WATCHDOG_H
