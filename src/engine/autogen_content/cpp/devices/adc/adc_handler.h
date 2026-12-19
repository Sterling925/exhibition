// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef ADC_HANDLER_H
#define ADC_HANDLER_H

#include <stdint.h>

#include "main.h"
#include "../../communication/i_sub_address_handler.h"
#include "../../communication/i_clock.h"


/// @brief Sub-address handler for one ADC channel.
/// @details
/// Recognized opcodes:
///   - 0x01 SAMPLE : trigger a single conversion. Response is 6 bytes:
///                   uint16 raw counts little-endian (bytes 0-1), then
///                   uint32 BC-synchronized millisecond timestamp
///                   little-endian (bytes 2-5).
/// Several handlers may share one ADC (one per channel). Before each
/// conversion the handler makes its own channel the ADC's single regular
/// conversion (rank 1, with its sampling time), so it reads its channel
/// whatever CubeMX put in the sequence and whichever handler ran last. The
/// ADC is expected in CubeMX's default single-conversion setup (scan off,
/// one regular conversion, software trigger, no DMA).
///
/// Parts whose ADC selects channels with a bitmask instead of ranks
/// (STM32F0/L0/G0/C0/WL/U0, where `ADC_RANK_CHANNEL_NUMBER` is defined)
/// keep CubeMX's channel selection: there a handler converts what CubeMX
/// configured, so give each such ADC a single channel.
class AdcHandler : public ISubAddressHandler {
    public:

    /// @brief Construct bound to a specific HAL peripheral.
    /// @param hadc HAL ADC handle (e.g. `&hadc1`). Must outlive *this*.
    /// @param channel HAL channel constant (e.g. `ADC_CHANNEL_3` for ADC1_IN3).
    /// @param sampling_time HAL sampling-time constant programmed with the
    ///        channel (e.g. `ADC_SAMPLETIME_3CYCLES`).
    /// @param clock Read-only BC-synchronized clock; used to stamp each sample response. Must outlive *this*.
    AdcHandler(ADC_HandleTypeDef* hadc, uint32_t channel, uint32_t sampling_time,
               const IClock& clock);

    Status handle(const MessageHeader& cmd_header,
                  uint8_t const* cmd_payload,
                  uint8_t* resp_buf,
                  uint32_t resp_buf_max,
                  uint32_t& resp_len_out) override;

    private:

    /// @brief Make this handler's channel the ADC's single regular
    ///        conversion (see the class description).
    HAL_StatusTypeDef select_channel();

    ADC_HandleTypeDef* m_hadc;
    uint32_t           m_channel;
    uint32_t           m_sampling_time;

    /// @brief BC-synchronized clock; stamped into every SAMPLE response.
    const IClock& m_clock;
};


#endif // ADC_HANDLER_H
