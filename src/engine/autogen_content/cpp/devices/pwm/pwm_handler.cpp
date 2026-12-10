// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#include "pwm_handler.h"

#include "../../generated/command_ids.h"
#include "../common/helper_functions.h"


namespace {

/// @brief Largest value the timer's counter, ARR and CCRx registers hold:
///        0xFFFFFFFF on 32-bit timers (e.g. TIM2/TIM5 on STM32F4), else
///        0xFFFF. Parts whose CMSIS header has no 32-bit timer macro have
///        only 16-bit timers.
uint32_t counter_max(TIM_TypeDef* instance)
{
#if defined(IS_TIM_32B_COUNTER_INSTANCE)
    if (IS_TIM_32B_COUNTER_INSTANCE(instance)) {
        return 0xFFFFFFFFu;
    }
#else
    (void)instance;
#endif
    return 0xFFFFu;
}


/// @brief Compare (CCRx) value giving `duty_x100` hundredths of a percent.
/// @details
/// In PWM mode 1 (up-counting, CubeMX's default) the output is active
/// while CNT < CCRx and the counter runs 0..ARR, so a period is ARR + 1
/// counts: CCRx = (ARR + 1) * duty is exact, and CCRx = ARR + 1 holds the
/// output active for the whole period (100%).
///
/// When ARR is already the counter's maximum (e.g. 65535 on a 16-bit
/// timer), ARR + 1 does not fit in CCRx: the register would keep only the
/// low bits and 100% would wrap to 0%. The value is clamped to the maximum
/// instead, so 100% is one count short of the period (65535/65536).
uint32_t duty_to_compare(uint32_t arr, uint32_t duty_x100, uint32_t max)
{
    const uint64_t pulse = ((static_cast<uint64_t>(arr) + 1u) * duty_x100) / 10000u;
    return (pulse > max) ? max : static_cast<uint32_t>(pulse);
}

} // namespace


PwmHandler::PwmHandler(TIM_HandleTypeDef* htim, uint32_t channel, const IClock& clock)
    : m_htim(htim)
    , m_channel(channel)
    , m_clock(clock)
{
}


Status PwmHandler::handle(const MessageHeader& cmd_header,
                          uint8_t const* cmd_payload,
                          uint8_t* resp_buf,
                          uint32_t resp_buf_max,
                          uint32_t& resp_len_out)
{
    resp_len_out = 0;

    if (cmd_header.get_size_bytes() < 1 || cmd_payload == nullptr) {
        if (resp_buf_max >= 1) {
            resp_buf[0] = 0xE0;
            resp_len_out = 1;
        }
        return Status::HandlerError;
    }

    const uint8_t op = cmd_payload[0];
    switch (static_cast<PwmCmd>(op)) {
        case PwmCmd::SetDuty: {
            if (cmd_header.get_size_bytes() < 3) {
                return Status::HandlerError;
            }
            const uint32_t duty_x100 = extract_u16_le(cmd_payload + 1);
            if (duty_x100 > 10000u) {
                return Status::HandlerError;
            }
            const uint32_t pulse = duty_to_compare(__HAL_TIM_GET_AUTORELOAD(m_htim),
                                                   duty_x100,
                                                   counter_max(m_htim->Instance));
            __HAL_TIM_SET_COMPARE(m_htim, m_channel, pulse);

            // HAL_TIM_PWM_Start returns HAL_ERROR for a channel it already
            // started (state BUSY), so start the channel only once. Later
            // SET_DUTY commands just move the compare value; CubeMX enables
            // CCRx preload, so the new duty applies from the next period.
            if (HAL_TIM_GetChannelState(m_htim, m_channel) != HAL_TIM_CHANNEL_STATE_BUSY
                && HAL_TIM_PWM_Start(m_htim, m_channel) != HAL_OK) {
                return Status::HandlerError;
            }
            return Status::Ok;
        }
        default:
            if (resp_buf_max >= 1) {
                resp_buf[0] = op;
                resp_len_out = 1;
            }
            return Status::HandlerError;
    }
}
