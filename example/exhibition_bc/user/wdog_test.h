// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef USER_WDOG_TEST_H
#define USER_WDOG_TEST_H

#include <stdint.h>

#include "rt_client.h"
#include "host/serial_frame_transport.h"


/// @brief Board test for the communication watchdog, using the jumper from
///        PB4 (TIM3 CH1 PWM) to PD10 (GPIO input).
/// @details Three phases, each with a 200 ms limit:
///   1. Kicked: arm, then call get_sys_tick() every 50 ms for 2 s. The RT
///      must keep answering with a rising uptime (no reset).
///   2. Disabled: disarm, stay silent for 1 s, then read the uptime. The RT
///      must still answer with a rising uptime.
///   3. Silent: run the PWM at 50% and check PD10 sees it, re-arm, and stay
///      silent for 1 s. The RT must reset. Over USB CDC it re-enumerates, so
///      the port is closed and reopened (polling up to 10 s). After the reset
///      the fingerprint must match, the RT uptime must be shorter than the
///      time since the BC went silent, the reset cause must be software, and
///      PD10 must never read high (the PWM is back to its stopped, power-on
///      state).
/// @param client : The client to send the commands to
/// @param serial : The serial transport under @p client; closed and reopened
///                 around the reset in phase 3
/// @param dev : Serial device to reopen
/// @param baud : Baud rate to reopen with
/// @return Ok when all three phases pass; otherwise the failing call's status,
///         HandlerError for a failed check, or TransportError if the port did
///         not come back
Status wdog_test_run(RtClient& client, SerialFrameTransport& serial,
                     char const* dev, uint32_t baud);


#endif // USER_WDOG_TEST_H
