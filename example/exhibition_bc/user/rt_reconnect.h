// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef USER_RT_RECONNECT_H
#define USER_RT_RECONNECT_H

#include <stdint.h>

#include "rt_client.h"
#include "host/serial_frame_transport.h"
#include "host/std_steady_clock.h"


/// @brief Reconnect to the RT after it reset: close the port, reopen it once
///        the RT has re-enumerated (over USB CDC the port vanishes during the
///        reset), then confirm the API fingerprint.
/// @param client : The client to verify the fingerprint through
/// @param serial : The serial transport under @p client
/// @param dev : Serial device to reopen
/// @param baud : Baud rate to reopen with
/// @param host : Host clock that @p start_ms was read from
/// @param start_ms : When the reset was provoked, on @p host
/// @param timeout_ms : Give up this long after @p start_ms
/// @param tag : Prefix for the failure messages, e.g. "  3."
/// @return Ok once reconnected with a matching fingerprint; TransportError if
///         the port did not come back in time; otherwise the fingerprint
///         check's status
Status rt_reconnect(RtClient& client, SerialFrameTransport& serial,
                    char const* dev, uint32_t baud,
                    const StdSteadyClock& host, uint32_t start_ms,
                    uint32_t timeout_ms, char const* tag);


#endif // USER_RT_RECONNECT_H
