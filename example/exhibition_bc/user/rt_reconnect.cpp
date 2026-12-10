// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#include "rt_reconnect.h"

#include <cstdio>

#include "host/delay.h"


namespace {

constexpr uint32_t kReconnectPollMs  = 100u;
constexpr uint32_t kFingerprintTries = 5u;

} // namespace


Status rt_reconnect(RtClient& client, SerialFrameTransport& serial,
                    char const* dev, uint32_t baud,
                    const StdSteadyClock& host, uint32_t start_ms,
                    uint32_t timeout_ms, char const* tag)
{
    serial.close();
    bool reopened = false;
    while (host.now_ms() - start_ms < timeout_ms) {
        if (serial.open(dev, baud)) {
            reopened = true;
            break;
        }
        delay(kReconnectPollMs);
    }
    if (!reopened) {
        std::printf("%s FAILED: %s did not come back within %u ms\n",
                    tag, dev, static_cast<unsigned>(timeout_ms));
        return Status::TransportError;
    }

    Status s = Status::Timeout;
    for (uint32_t i = 0u; i < kFingerprintTries && s != Status::Ok; ++i) {
        if (i > 0u) {
            delay(kReconnectPollMs);
        }
        s = client.verify_fingerprint();
    }
    if (s != Status::Ok) {
        std::printf("%s FAILED: fingerprint check after reconnecting: %s\n",
                    tag, status_to_string(s));
    }
    return s;
}
