// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#include "wdog_test.h"

#include <cstdio>

#include "host/delay.h"
#include "host/std_steady_clock.h"


namespace {

constexpr uint32_t kLimitMs            = 200u;
constexpr uint32_t kKickPeriodMs       = 50u;
constexpr uint32_t kKickPhaseMs        = 2000u;
constexpr uint32_t kSilenceMs          = 1000u;
constexpr uint32_t kReconnectTimeoutMs = 10000u;
constexpr uint32_t kReconnectPollMs    = 100u;
constexpr uint32_t kFingerprintTries   = 5u;
constexpr uint32_t kPd10Reads          = 500u;
constexpr uint32_t kHalfDuty           = 5000u;   // 50.00%


/// @brief Read PD10 @p reads times and report the share of high readings.
Status pd10_high_pct(RtClient& client, uint32_t reads, double& pct_out)
{
    uint32_t high = 0u;
    for (uint32_t i = 0u; i < reads; ++i) {
        bool level = false;
        const Status s = client.gpio_PD10.read(level);
        if (s != Status::Ok) {
            std::printf("  PD10 read failed: %s\n", status_to_string(s));
            return s;
        }
        if (level) {
            ++high;
        }
    }
    pct_out = 100.0 * static_cast<double>(high) / static_cast<double>(reads);
    return Status::Ok;
}


/// @brief Phase 1: arm, then keep the RT alive with a command every
///        kKickPeriodMs for kKickPhaseMs. The uptime must keep rising.
Status phase_kicked(RtClient& client, const StdSteadyClock& host)
{
    uint32_t uptime = 0u;
    Status s = client.get_sys_tick(uptime);
    if (s != Status::Ok) {
        std::printf("  1. FAILED: get_sys_tick %s\n", status_to_string(s));
        return s;
    }
    s = client.comms_watchdog_enable(kLimitMs);
    if (s != Status::Ok) {
        std::printf("  1. FAILED: comms_watchdog_enable(%u) %s\n",
                    static_cast<unsigned>(kLimitMs), status_to_string(s));
        return s;
    }

    const uint32_t start = host.now_ms();
    uint32_t kicks = 0u;
    while (host.now_ms() - start < kKickPhaseMs) {
        delay(kKickPeriodMs);
        uint32_t now_up = 0u;
        s = client.get_sys_tick(now_up);
        if (s != Status::Ok) {
            std::printf("  1. FAILED: get_sys_tick %s after %u kicks -- did the RT "
                        "reset while being kicked?\n",
                        status_to_string(s), static_cast<unsigned>(kicks));
            return s;
        }
        if (now_up < uptime) {
            std::printf("  1. FAILED: RT uptime went back from %u to %u ms -- it "
                        "reset while being kicked\n",
                        static_cast<unsigned>(uptime), static_cast<unsigned>(now_up));
            return Status::HandlerError;
        }
        uptime = now_up;
        ++kicks;
    }
    std::printf("  1. armed %u ms, kicked every %u ms for %u ms: %u kicks, no reset"
                "    PASS\n",
                static_cast<unsigned>(kLimitMs), static_cast<unsigned>(kKickPeriodMs),
                static_cast<unsigned>(kKickPhaseMs), static_cast<unsigned>(kicks));
    return Status::Ok;
}


/// @brief Phase 2: disarm and stay silent longer than the limit. The RT must
///        still answer afterwards with a rising uptime.
Status phase_disabled(RtClient& client)
{
    uint32_t before = 0u;
    Status s = client.get_sys_tick(before);
    if (s == Status::Ok) {
        s = client.comms_watchdog_disable();
    }
    if (s != Status::Ok) {
        std::printf("  2. FAILED: disarming %s\n", status_to_string(s));
        return s;
    }

    delay(kSilenceMs);

    uint32_t after = 0u;
    s = client.get_sys_tick(after);
    if (s != Status::Ok) {
        std::printf("  2. FAILED: no answer after %u ms of silence with the watchdog "
                    "disarmed (%s) -- it reset anyway?\n",
                    static_cast<unsigned>(kSilenceMs), status_to_string(s));
        return s;
    }
    if (after < before) {
        std::printf("  2. FAILED: RT uptime went back from %u to %u ms -- it reset "
                    "with the watchdog disarmed\n",
                    static_cast<unsigned>(before), static_cast<unsigned>(after));
        return Status::HandlerError;
    }
    std::printf("  2. disarmed, silent for %u ms: still up (uptime %u -> %u ms)"
                "    PASS\n",
                static_cast<unsigned>(kSilenceMs), static_cast<unsigned>(before),
                static_cast<unsigned>(after));
    return Status::Ok;
}


/// @brief Close the port and reopen it once the RT has re-enumerated, then
///        confirm the fingerprint. Gives up @p timeout_ms after @p start_ms
///        (both on @p host).
Status reconnect(RtClient& client, SerialFrameTransport& serial,
                 char const* dev, uint32_t baud,
                 const StdSteadyClock& host, uint32_t start_ms, uint32_t timeout_ms)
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
        std::printf("  3. FAILED: %s did not come back within %u ms\n",
                    dev, static_cast<unsigned>(timeout_ms));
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
        std::printf("  3. FAILED: fingerprint check after reconnecting: %s\n",
                    status_to_string(s));
    }
    return s;
}


/// @brief Phase 3: run the PWM, arm, go silent. The RT must reset and come
///        back with the PWM stopped.
Status phase_silent(RtClient& client, SerialFrameTransport& serial,
                    char const* dev, uint32_t baud, const StdSteadyClock& host)
{
    Status s = client.pwm_htim3_ch1.set_duty(kHalfDuty);
    if (s != Status::Ok) {
        std::printf("  3. FAILED: set_duty(50%%) %s\n", status_to_string(s));
        return s;
    }
    delay(10u);
    double pct = 0.0;
    s = pd10_high_pct(client, kPd10Reads, pct);
    if (s != Status::Ok) {
        return s;
    }
    if (pct < 20.0 || pct > 80.0) {
        std::printf("  3. FAILED: PD10 high %.1f%% with the PWM at 50%% -- is the "
                    "PB4 -> PD10 jumper in place?\n", pct);
        client.pwm_htim3_ch1.set_duty(0u);
        return Status::HandlerError;
    }
    std::printf("  3. PWM 50%% on PB4, PD10 high %.1f%% of %u reads\n",
                pct, static_cast<unsigned>(kPd10Reads));

    s = client.comms_watchdog_enable(kLimitMs);
    if (s != Status::Ok) {
        std::printf("  3. FAILED: comms_watchdog_enable(%u) %s\n",
                    static_cast<unsigned>(kLimitMs), status_to_string(s));
        return s;
    }
    const uint32_t silent_from = host.now_ms();
    delay(kSilenceMs);
    std::printf("     armed %u ms, silent for %u ms; reconnecting to %s...\n",
                static_cast<unsigned>(kLimitMs), static_cast<unsigned>(kSilenceMs), dev);

    s = reconnect(client, serial, dev, baud, host, silent_from,
                  kSilenceMs + kReconnectTimeoutMs);
    if (s != Status::Ok) {
        return s;
    }

    uint32_t uptime = 0u;
    s = client.get_sys_tick(uptime);
    const uint32_t silent_for = host.now_ms() - silent_from;
    if (s != Status::Ok) {
        std::printf("  3. FAILED: get_sys_tick after reconnecting: %s\n",
                    status_to_string(s));
        return s;
    }
    if (uptime >= silent_for) {
        std::printf("  3. FAILED: RT uptime %u ms is not shorter than the %u ms since "
                    "the BC went silent -- it did not reset\n",
                    static_cast<unsigned>(uptime), static_cast<unsigned>(silent_for));
        client.comms_watchdog_disable();
        client.pwm_htim3_ch1.set_duty(0u);
        return Status::HandlerError;
    }
    std::printf("     RT reset: uptime %u ms, %u ms after the BC went silent\n",
                static_cast<unsigned>(uptime), static_cast<unsigned>(silent_for));

    s = pd10_high_pct(client, kPd10Reads, pct);
    if (s != Status::Ok) {
        return s;
    }
    if (pct > 0.0) {
        std::printf("  3. FAILED: PD10 high %.1f%% after the reset -- the PWM is not "
                    "back to its stopped default\n", pct);
        return Status::HandlerError;
    }
    std::printf("  3. silent while armed: RT reset, PD10 never high (PWM stopped)"
                "    PASS\n");
    return Status::Ok;
}

} // namespace


Status wdog_test_run(RtClient& client, SerialFrameTransport& serial,
                     char const* dev, uint32_t baud)
{
    std::printf("Comms watchdog test: %u ms limit, PB4 -> PD10 jumper\n",
                static_cast<unsigned>(kLimitMs));
    const StdSteadyClock host;

    Status s = phase_kicked(client, host);
    if (s == Status::Ok) {
        s = phase_disabled(client);
    }
    if (s == Status::Ok) {
        s = phase_silent(client, serial, dev, baud, host);
    }
    std::printf("Comms watchdog test %s\n", (s == Status::Ok) ? "PASSED" : "FAILED");
    return s;
}
