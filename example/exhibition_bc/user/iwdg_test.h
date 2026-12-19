// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef USER_IWDG_TEST_H
#define USER_IWDG_TEST_H

#include <stdint.h>

#include "rt_client.h"
#include "host/serial_frame_transport.h"


/// @brief Board test for the RT's independent watchdog (IWDG), for the
///        STM32F407 Discovery example (prescaler 32, reload 293).
/// @details Disarms the communication watchdog first, so the IWDG is the only
///          thing that can reset the RT. Three phases:
///   1. Configured: read the IWDG prescaler and reload registers with
///      read_memory(); they must hold /32 and 293.
///   2. Soak: call get_sys_tick() every 100 ms for 10 s. The uptime must keep
///      rising (tick_rt() keeps the IWDG fed; no spurious reset).
///   3. Hang: read_memory() from an address with nothing behind it, which
///      sends the RT into the HardFault handler's endless loop. Without the
///      IWDG it would stay there until power-cycled. The request must go
///      unanswered. After waiting 1 s (past the IWDG's slowest timeout) the
///      RT must come back (the port is reopened, polling up to 10 s), its
///      uptime must be shorter than the time since the hang, get_reset_cause()
///      must name the IWDG, and RCC_CSR must hold no reset flags (init_rt()
///      clears them after recording the cause).
/// @param client : The client to send the commands to
/// @param serial : The serial transport under @p client; closed and reopened
///                 around the reset in phase 3
/// @param dev : Serial device to reopen
/// @param baud : Baud rate to reopen with
/// @return Ok when all three phases pass; otherwise the failing call's status,
///         HandlerError for a failed check, or TransportError if the port did
///         not come back
Status iwdg_test_run(RtClient& client, SerialFrameTransport& serial,
                     char const* dev, uint32_t baud);


#endif // USER_IWDG_TEST_H
