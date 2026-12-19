// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#include "adc_handler.h"

#include "../../generated/command_ids.h"
#include "../common/helper_functions.h"

AdcHandler::AdcHandler(ADC_HandleTypeDef* hadc, uint32_t channel, uint32_t sampling_time,
                       const IClock& clock)
    : m_hadc(hadc)
    , m_channel(channel)
    , m_sampling_time(sampling_time)
    , m_clock(clock)
{
}


HAL_StatusTypeDef AdcHandler::select_channel()
{
#if defined(ADC_RANK_CHANNEL_NUMBER)
    // Bitmask channel selection (STM32F0/L0/G0/...): HAL_ADC_ConfigChannel
    // adds a channel to the set rather than replacing rank 1, so keep
    // CubeMX's selection (see the class description).
    return HAL_OK;
#else
    ADC_ChannelConfTypeDef config = {};
    config.Channel = m_channel;
#if defined(ADC_REGULAR_RANK_1)
    config.Rank = ADC_REGULAR_RANK_1;   // encoded ranks (F1, F3, L4, G4, H7, ...)
#else
    config.Rank = 1u;                   // plain rank number (F2, F4, F7, L1)
#endif
    config.SamplingTime = m_sampling_time;
#if defined(ADC_SINGLE_ENDED)
    config.SingleDiff = ADC_SINGLE_ENDED;
#endif
#if defined(ADC_OFFSET_NONE)
    config.OffsetNumber = ADC_OFFSET_NONE;
#endif
    return HAL_ADC_ConfigChannel(m_hadc, &config);
#endif
}


Status AdcHandler::handle(const MessageHeader& cmd_header,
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
    switch (static_cast<AdcCmd>(op)) {
        case AdcCmd::Sample: {
            if (resp_buf_max < 6) {
                return Status::HandlerError;
            }
            if (select_channel() != HAL_OK) {
                return Status::HandlerError;
            }
            if (HAL_ADC_Start(m_hadc) != HAL_OK) {
                return Status::HandlerError;
            }
            if (HAL_ADC_PollForConversion(m_hadc, 10) != HAL_OK) {
                HAL_ADC_Stop(m_hadc);
                return Status::HandlerError;
            }
            const uint32_t counts = HAL_ADC_GetValue(m_hadc);
            HAL_ADC_Stop(m_hadc);
            emplace_u16_le(resp_buf, counts);
            // Return synchronized timestamp, or systick if
            // not synchronized.
            emplace_u32_le(resp_buf + 2 , m_clock.now_bc_ms());
            resp_len_out = sizeof(uint16_t) + sizeof(uint32_t);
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
