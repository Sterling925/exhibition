// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef USER_ADC_TEST_H
#define USER_ADC_TEST_H

#include <stdint.h>

#include "rt_client.h"


/// @brief Check that two ADC handlers sharing ADC1 each read their own
///        channel.
/// @details
/// Needs two jumpers: PD12 (green LED) to PB0 (ADC1_IN8) and PD13 (orange
/// LED) to PB1 (ADC1_IN9). Each phase drives one LED pin high and the other
/// low, then samples IN8 and IN9 alternately @p rounds times. Each channel
/// must follow its own LED pin: the driven-high channel stays above 75% of
/// full scale, the driven-low one below 25%. If a handler read another
/// channel (both handlers returning the same conversion), the two channels
/// could not land on opposite sides. Prints min/mean/max per channel and
/// phase, and leaves both LEDs off.
/// @param client : The client to send the commands to
/// @param rounds : IN8/IN9 sample pairs per phase
/// @return Ok when both phases pass, HandlerError when a phase fails, or
///         the status of a failed command
Status adc_test_run(RtClient& client, uint32_t rounds);


#endif // USER_ADC_TEST_H
