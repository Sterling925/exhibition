// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef USER_PWM_TEST_H
#define USER_PWM_TEST_H

#include <stdint.h>

#include "rt_client.h"


/// @brief Sweep PWM TIM3 CH1 (PB4) through 0, 25, 50, 75 and 100% and
///        measure the pin through a jumper from PB4 to the GPIO input PD10.
/// @details
/// Each duty is sent twice, because a second SET_DUTY on a running channel
/// used to be rejected. PD10 is then read @p samples times and the share of
/// high readings is compared with the duty. The reads are not synchronized
/// with the ~1.28 kHz PWM, so that share approximates the duty cycle.
/// Prints one table row per step plus hints for any failure, and leaves the
/// channel at 0%.
/// @param client : The client to send the commands to
/// @param samples : PD10 reads per duty step
/// @return Ok when every SET_DUTY succeeded and every step was within
///         tolerance, HandlerError on a failed step, or the status of a
///         failed PD10 read
Status pwm_test_run(RtClient& client, uint32_t samples);


#endif // USER_PWM_TEST_H
