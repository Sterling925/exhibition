// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#include "adc_test.h"

#include <cstdio>

#include "host/delay.h"


namespace {

/// Full scale of a 12-bit conversion (CubeMX's default ADC resolution).
constexpr uint32_t kFullScale = 4095u;
/// A channel driven high must read above this, one driven low below kLowMax.
constexpr uint32_t kHighMin = kFullScale * 3u / 4u;
constexpr uint32_t kLowMax = kFullScale / 4u;
/// Time for the LED pins and ADC inputs to settle after switching.
constexpr uint32_t kSettleMs = 10;

struct ChannelStats {
    uint32_t min = 0xFFFFFFFFu;
    uint32_t max = 0;
    uint64_t sum = 0;
    uint32_t n = 0;

    void add(uint16_t counts)
    {
        min = (counts < min) ? counts : min;
        max = (counts > max) ? counts : max;
        sum += counts;
        ++n;
    }

    uint32_t mean() const { return n ? static_cast<uint32_t>(sum / n) : 0u; }
};


Status set_led(GpioOutputClient& led, bool on)
{
    return on ? led.set() : led.clear();
}


void print_row(const char* name, bool driven_high, const ChannelStats& s, bool ok)
{
    std::printf("    %-9s %-4s  %5u  %5u  %5u   %s\n",
                name, driven_high ? "high" : "low",
                static_cast<unsigned>(s.min), static_cast<unsigned>(s.mean()),
                static_cast<unsigned>(s.max), ok ? "PASS" : "FAIL");
}


/// Drive PD12/PD13, then sample IN8 and IN9 alternately and check that each
/// follows its own pin. Sets @p pass_out to the phase result.
Status run_phase(RtClient& client, bool pd12_high, uint32_t rounds, bool& pass_out)
{
    Status s = set_led(client.gpio_PD12, pd12_high);
    if (s == Status::Ok) {
        s = set_led(client.gpio_PD13, !pd12_high);
    }
    if (s != Status::Ok) {
        std::printf("  LED write failed: %s\n", status_to_string(s));
        return s;
    }
    delay(kSettleMs);

    ChannelStats in8;
    ChannelStats in9;
    for (uint32_t i = 0; i < rounds; ++i) {
        uint16_t counts = 0;
        uint32_t timestamp_ms = 0;
        s = client.adc_hadc1_ch8.sample(counts, timestamp_ms);
        if (s != Status::Ok) {
            std::printf("  IN8 sample failed: %s\n", status_to_string(s));
            return s;
        }
        in8.add(counts);
        s = client.adc_hadc1_ch9.sample(counts, timestamp_ms);
        if (s != Status::Ok) {
            std::printf("  IN9 sample failed: %s\n", status_to_string(s));
            return s;
        }
        in9.add(counts);
    }

    const bool in8_ok = pd12_high ? in8.min >= kHighMin : in8.max <= kLowMax;
    const bool in9_ok = pd12_high ? in9.max <= kLowMax : in9.min >= kHighMin;
    std::printf("  PD12 %s, PD13 %s\n", pd12_high ? "high" : "low", pd12_high ? "low" : "high");
    std::printf("    channel   pin     min   mean    max\n");
    print_row("IN8 (PB0)", pd12_high, in8, in8_ok);
    print_row("IN9 (PB1)", !pd12_high, in9, in9_ok);
    pass_out = in8_ok && in9_ok;
    return Status::Ok;
}

} // namespace


Status adc_test_run(RtClient& client, uint32_t rounds)
{
    if (rounds == 0) {
        rounds = 1;
    }
    std::printf("ADC test: ADC1 IN8 (PB0) <- PD12, IN9 (PB1) <- PD13, %u sample pairs per phase\n",
                static_cast<unsigned>(rounds));
    std::printf("  pass: driven-high channel min >= %u, driven-low channel max <= %u (of %u)\n",
                static_cast<unsigned>(kHighMin), static_cast<unsigned>(kLowMax),
                static_cast<unsigned>(kFullScale));

    bool pass = true;
    Status s = Status::Ok;
    static constexpr bool kPd12High[] = {true, false};
    for (bool pd12_high : kPd12High) {
        bool phase_pass = false;
        s = run_phase(client, pd12_high, rounds, phase_pass);
        if (s != Status::Ok) {
            break;
        }
        pass = pass && phase_pass;
    }

    client.gpio_PD12.clear();
    client.gpio_PD13.clear();

    if (s != Status::Ok) {
        std::printf("ADC test aborted\n");
        return s;
    }
    if (!pass) {
        std::printf("  hint: if IN8 and IN9 read alike in both phases, a handler is not\n"
                    "        selecting its own channel (RT firmware predates the fix), or\n"
                    "        the jumpers are not PD12 -> PB0 and PD13 -> PB1.\n");
        std::printf("ADC test FAILED\n");
        return Status::HandlerError;
    }
    std::printf("ADC test PASSED\n");
    return Status::Ok;
}
