// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#include "pwm_test.h"

#include <cmath>
#include <cstdio>

#include "host/delay.h"


namespace {

/// Allowed gap between measured and commanded duty, in percentage points.
/// 1000 reads at 50% have a standard deviation of about 1.6 points.
constexpr double kTolerancePct = 5.0;

/// Wait after SET_DUTY before sampling. The RT applies a new duty at the
/// next PWM period (~0.78 ms for TIM3 at 84 MHz with ARR 65535).
constexpr uint32_t kSettleMs = 10;

constexpr uint16_t kDuties[] = {0, 2500, 5000, 7500, 10000};
constexpr size_t kSteps = sizeof(kDuties) / sizeof(kDuties[0]);

struct StepResult {
    Status first;      // status of the first SET_DUTY
    Status second;     // status of the repeated SET_DUTY
    double high_pct;   // share of PD10 reads that were high
    bool ok;
};


/// Read PD10 @p samples times and count the high readings.
Status count_high(RtClient& client, uint32_t samples, uint32_t& high_out)
{
    high_out = 0;
    for (uint32_t i = 0; i < samples; ++i) {
        bool level = false;
        const Status s = client.gpio_PD10.read(level);
        if (s != Status::Ok) {
            return s;
        }
        if (level) {
            ++high_out;
        }
    }
    return Status::Ok;
}


/// Explain the likely cause of the failed steps.
void print_hints(const StepResult (&r)[kSteps])
{
    const StepResult& zero = r[0];
    const StepResult& half = r[2];
    const StepResult& full = r[kSteps - 1];

    bool rejected = false;
    bool any_high = false;
    for (const StepResult& s : r) {
        rejected = rejected || s.first != Status::Ok || s.second != Status::Ok;
        any_high = any_high || s.high_pct > 0.0;
    }

    if (rejected) {
        std::printf("  hint: a SET_DUTY was rejected. If it is the 2nd set of a step, the RT\n"
                    "        firmware predates the start-once fix: flash the current build.\n");
    }
    if (!any_high) {
        std::printf("  hint: PD10 never read high. Check the jumper from PB4 to PD10.\n");
    } else if (zero.high_pct > kTolerancePct) {
        std::printf("  hint: PD10 reads high with the PWM at 0%%. Check the jumper from PB4\n"
                    "        to PD10; PD10 has no pull resistor and floats when unconnected.\n");
    } else if (std::fabs(half.high_pct - 50.0) <= kTolerancePct && full.high_pct < 50.0) {
        std::printf("  hint: 100%% reads low while 50%% is correct: the RT firmware predates\n"
                    "        the 100%% clamp fix (100%% wrapped to 0%%). Flash the current build.\n");
    }
}

} // namespace


Status pwm_test_run(RtClient& client, uint32_t samples)
{
    if (samples == 0) {
        samples = 1;
    }
    std::printf("PWM test: TIM3 CH1 (PB4) measured on PD10, %u reads per step\n",
                static_cast<unsigned>(samples));
    std::printf("   duty    1st set        2nd set        PD10 high  result\n");

    StepResult results[kSteps];
    bool pass = true;

    for (size_t i = 0; i < kSteps; ++i) {
        const uint16_t duty = kDuties[i];
        StepResult& r = results[i];

        r.first = client.pwm_htim3_ch1.set_duty(duty);
        r.second = client.pwm_htim3_ch1.set_duty(duty);
        delay(kSettleMs);

        uint32_t high = 0;
        const Status read_status = count_high(client, samples, high);
        if (read_status != Status::Ok) {
            std::printf("  PD10 read failed: %s\n", status_to_string(read_status));
            client.pwm_htim3_ch1.set_duty(0);
            return read_status;
        }

        const double want_pct = duty / 100.0;
        r.high_pct = 100.0 * high / samples;
        r.ok = r.first == Status::Ok
               && r.second == Status::Ok
               && std::fabs(r.high_pct - want_pct) <= kTolerancePct;
        pass = pass && r.ok;

        std::printf("  %6.2f%%  %-13s  %-13s  %6.2f%%    %s\n",
                    want_pct,
                    status_to_string(r.first),
                    status_to_string(r.second),
                    r.high_pct,
                    r.ok ? "PASS" : "FAIL");
    }

    client.pwm_htim3_ch1.set_duty(0);

    if (pass) {
        std::printf("PWM test PASSED (tolerance +/-%.1f points)\n", kTolerancePct);
        return Status::Ok;
    }
    print_hints(results);
    std::printf("PWM test FAILED\n");
    return Status::HandlerError;
}
