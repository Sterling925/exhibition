// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#include "iwdg_test.h"

#include <cstdio>

#include "host/delay.h"
#include "host/std_steady_clock.h"
#include "rt_reconnect.h"


namespace {

// STM32F407 register addresses (RM0090).
constexpr uint32_t kIwdgPr      = 0x40003004u;   // IWDG prescaler register
constexpr uint32_t kIwdgRlr     = 0x40003008u;   // IWDG reload register
constexpr uint32_t kRccCsr      = 0x40023874u;   // RCC control/status register
constexpr uint32_t kResetFlags  = 0xFE000000u;   // RCC_CSR bits 25..31: reset flags

// The example .ioc's IWDG configuration: PR = 3 selects /32.
constexpr uint32_t kExpectedPr  = 3u;
constexpr uint32_t kExpectedRlr = 293u;

// First byte past the F407's 128 KB of SRAM: nothing answers there, so a read
// bus-faults into HardFault_Handler, which loops forever.
constexpr uint32_t kFaultAddress = 0x20020000u;

// Longer than the IWDG's slowest timeout (553 ms with the LSI at 17 kHz).
// Reopening the port before the reset would catch the old, about-to-vanish
// device and fail the fingerprint check.
constexpr uint32_t kResetWaitMs        = 1000u;

constexpr uint32_t kSoakMs             = 10000u;
constexpr uint32_t kSoakPollMs         = 100u;
constexpr uint32_t kReconnectTimeoutMs = 10000u;


/// @brief Read a 32-bit little-endian word from RT memory.
Status read_u32(RtClient& client, uint32_t address, uint32_t& value_out)
{
    uint8_t b[4] = {0u, 0u, 0u, 0u};
    const Status s = client.read_memory(address, 4u, b);
    if (s == Status::Ok) {
        value_out = static_cast<uint32_t>(b[0])
                  | (static_cast<uint32_t>(b[1]) << 8)
                  | (static_cast<uint32_t>(b[2]) << 16)
                  | (static_cast<uint32_t>(b[3]) << 24);
    }
    return s;
}


/// @brief Phase 1: the IWDG registers hold the .ioc's prescaler and reload.
Status phase_configured(RtClient& client)
{
    uint32_t pr = 0u;
    uint32_t rlr = 0u;
    Status s = read_u32(client, kIwdgPr, pr);
    if (s == Status::Ok) {
        s = read_u32(client, kIwdgRlr, rlr);
    }
    if (s != Status::Ok) {
        std::printf("  1. FAILED: reading the IWDG registers: %s\n", status_to_string(s));
        return s;
    }
    pr &= 0x7u;
    rlr &= 0xFFFu;
    if (pr != kExpectedPr || rlr != kExpectedRlr) {
        std::printf("  1. FAILED: IWDG PR=%u RLR=%u, expected PR=%u (/32) RLR=%u -- is "
                    "the IWDG enabled in the .ioc?\n",
                    static_cast<unsigned>(pr), static_cast<unsigned>(rlr),
                    static_cast<unsigned>(kExpectedPr), static_cast<unsigned>(kExpectedRlr));
        return Status::HandlerError;
    }
    std::printf("  1. IWDG configured: PR=%u (/%u), RLR=%u (%u ms at 32 kHz)    PASS\n",
                static_cast<unsigned>(pr), 4u << pr, static_cast<unsigned>(rlr),
                static_cast<unsigned>((rlr + 1u) * (4u << pr) / 32u));
    return Status::Ok;
}


/// @brief Phase 2: keep talking for kSoakMs. The uptime must keep rising, so
///        the IWDG never fired while the RT was healthy.
Status phase_soak(RtClient& client, const StdSteadyClock& host)
{
    uint32_t uptime = 0u;
    Status s = client.get_sys_tick(uptime);
    if (s != Status::Ok) {
        std::printf("  2. FAILED: get_sys_tick %s\n", status_to_string(s));
        return s;
    }
    const uint32_t first = uptime;
    const uint32_t start = host.now_ms();
    uint32_t polls = 0u;
    while (host.now_ms() - start < kSoakMs) {
        delay(kSoakPollMs);
        uint32_t now_up = 0u;
        s = client.get_sys_tick(now_up);
        if (s != Status::Ok) {
            std::printf("  2. FAILED: get_sys_tick %s after %u polls -- did the IWDG "
                        "reset a healthy RT?\n",
                        status_to_string(s), static_cast<unsigned>(polls));
            return s;
        }
        if (now_up < uptime) {
            std::printf("  2. FAILED: RT uptime went back from %u to %u ms -- the IWDG "
                        "reset a healthy RT\n",
                        static_cast<unsigned>(uptime), static_cast<unsigned>(now_up));
            return Status::HandlerError;
        }
        uptime = now_up;
        ++polls;
    }
    std::printf("  2. soak: %u polls over %u ms, uptime %u -> %u ms, no reset    PASS\n",
                static_cast<unsigned>(polls), static_cast<unsigned>(kSoakMs),
                static_cast<unsigned>(first), static_cast<unsigned>(uptime));
    return Status::Ok;
}


/// @brief Phase 3: hang the RT in HardFault_Handler and require the IWDG to
///        reset it.
Status phase_hang(RtClient& client, SerialFrameTransport& serial,
                  char const* dev, uint32_t baud, const StdSteadyClock& host)
{
    uint32_t cause_before = 0u;
    Status s = client.get_reset_cause(cause_before);
    if (s != Status::Ok) {
        std::printf("  3. FAILED: get_reset_cause: %s\n", status_to_string(s));
        return s;
    }

    const uint32_t hang_from = host.now_ms();
    uint8_t junk[4] = {0u, 0u, 0u, 0u};
    s = client.read_memory(kFaultAddress, sizeof(junk), junk);
    if (s == Status::Ok) {
        std::printf("  3. FAILED: read_memory(0x%08X) answered -- the address does "
                    "not fault on this part, so the RT never hung\n",
                    static_cast<unsigned>(kFaultAddress));
        return Status::HandlerError;
    }
    std::printf("  3. read_memory(0x%08X) unanswered (%s): RT hung in HardFault\n",
                static_cast<unsigned>(kFaultAddress), status_to_string(s));

    while (host.now_ms() - hang_from < kResetWaitMs) {
        delay(10u);
    }
    std::printf("     waited %u ms for the IWDG; reconnecting to %s...\n",
                static_cast<unsigned>(kResetWaitMs), dev);

    s = rt_reconnect(client, serial, dev, baud, host, hang_from,
                     kResetWaitMs + kReconnectTimeoutMs, "  3.");
    if (s != Status::Ok) {
        return s;
    }

    uint32_t uptime = 0u;
    s = client.get_sys_tick(uptime);
    const uint32_t hung_for = host.now_ms() - hang_from;
    if (s != Status::Ok) {
        std::printf("  3. FAILED: get_sys_tick after reconnecting: %s\n",
                    status_to_string(s));
        return s;
    }
    if (uptime >= hung_for) {
        std::printf("  3. FAILED: RT uptime %u ms is not shorter than the %u ms since "
                    "the hang -- it did not reset\n",
                    static_cast<unsigned>(uptime), static_cast<unsigned>(hung_for));
        return Status::HandlerError;
    }

    // init_rt() latched the RCC reset flags into the reset cause and cleared
    // them, so the cause names only this reset and the register shows none.
    uint32_t cause = 0u;
    s = client.get_reset_cause(cause);
    if (s != Status::Ok) {
        std::printf("  3. FAILED: get_reset_cause after the reset: %s\n",
                    status_to_string(s));
        return s;
    }
    if (ResetCause::primary(cause) != ResetCause::kIwdg) {
        std::printf("  3. FAILED: reset cause %s (flags 0x%03X), expected IWDG\n",
                    ResetCause::name(ResetCause::primary(cause)),
                    static_cast<unsigned>(cause));
        return Status::HandlerError;
    }
    uint32_t csr = 0u;
    s = read_u32(client, kRccCsr, csr);
    if (s != Status::Ok) {
        std::printf("  3. FAILED: reading RCC_CSR: %s\n", status_to_string(s));
        return s;
    }
    if ((csr & kResetFlags) != 0u) {
        std::printf("  3. FAILED: RCC_CSR=0x%08X still holds reset flags -- init_rt() "
                    "did not clear them\n", static_cast<unsigned>(csr));
        return Status::HandlerError;
    }
    std::printf("     RT reset: uptime %u ms, %u ms after the hang; reset cause %s -> %s "
                "(flags 0x%03X), RCC_CSR flags cleared\n",
                static_cast<unsigned>(uptime), static_cast<unsigned>(hung_for),
                ResetCause::name(ResetCause::primary(cause_before)),
                ResetCause::name(ResetCause::primary(cause)),
                static_cast<unsigned>(cause));
    std::printf("  3. hung RT recovered by the IWDG    PASS\n");
    return Status::Ok;
}

} // namespace


Status iwdg_test_run(RtClient& client, SerialFrameTransport& serial,
                     char const* dev, uint32_t baud)
{
    std::printf("IWDG test: comms watchdog disarmed, only the IWDG can reset the RT\n");
    const StdSteadyClock host;

    Status s = client.comms_watchdog_disable();
    if (s != Status::Ok) {
        std::printf("  FAILED: comms_watchdog_disable %s\n", status_to_string(s));
    }
    if (s == Status::Ok) {
        s = phase_configured(client);
    }
    if (s == Status::Ok) {
        s = phase_soak(client, host);
    }
    if (s == Status::Ok) {
        s = phase_hang(client, serial, dev, baud, host);
    }
    std::printf("IWDG test %s\n", (s == Status::Ok) ? "PASSED" : "FAILED");
    return s;
}
