// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

/// @file main.h
/// @brief Minimal HAL stub for host-based device handler unit tests.
/// @details
/// Replaces the STM32 CubeMX main.h / HAL headers when compiling device
/// handler sources for the host test build. Test files define the globals
/// declared here (g_hal_adc_*) and set them before each test case to inject
/// the desired HAL behavior without touching real hardware.

#ifndef MAIN_H
#define MAIN_H

#include <stdint.h>

// ---------------------------------------------------------------------------
// ADC peripheral types and stubs
// ---------------------------------------------------------------------------

typedef struct { int dummy; } ADC_HandleTypeDef;

typedef enum {
    HAL_OK      = 0,
    HAL_ERROR   = 1,
    HAL_BUSY    = 2,
    HAL_TIMEOUT = 3
} HAL_StatusTypeDef;

/// Configurable return value for HAL_ADC_Start() — set in each test case.
extern HAL_StatusTypeDef g_hal_adc_start_result;

/// Configurable return value for HAL_ADC_PollForConversion() — set in each test case.
extern HAL_StatusTypeDef g_hal_adc_poll_result;

/// Configurable value returned by HAL_ADC_GetValue() — set in each test case.
extern uint32_t g_hal_adc_value;

/// F2/F4/F7-style channel configuration: no SingleDiff / OffsetNumber, and
/// ADC_REGULAR_RANK_1 undefined, so the handler takes the plain rank-number path.
typedef struct {
    uint32_t Channel;
    uint32_t Rank;
    uint32_t SamplingTime;
} ADC_ChannelConfTypeDef;

/// Configurable return value for HAL_ADC_ConfigChannel() — set in each test case.
extern HAL_StatusTypeDef g_hal_adc_config_result;

/// Last configuration passed to HAL_ADC_ConfigChannel().
extern ADC_ChannelConfTypeDef g_hal_adc_last_config;

/// Number of HAL_ADC_ConfigChannel() / HAL_ADC_Start() calls.
extern uint32_t g_hal_adc_config_calls;
extern uint32_t g_hal_adc_start_calls;

/// g_hal_adc_config_calls as it stood at the most recent HAL_ADC_Start(), so a
/// test can check the channel was selected before the conversion began.
extern uint32_t g_hal_adc_config_calls_at_start;

inline HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef*, ADC_ChannelConfTypeDef* config)
{
    ++g_hal_adc_config_calls;
    g_hal_adc_last_config = *config;
    return g_hal_adc_config_result;
}

inline HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef*)
{
    ++g_hal_adc_start_calls;
    g_hal_adc_config_calls_at_start = g_hal_adc_config_calls;
    return g_hal_adc_start_result;
}

inline HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef*, uint32_t)
{
    return g_hal_adc_poll_result;
}

inline uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef*)
{
    return g_hal_adc_value;
}

inline HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef*)
{
    return HAL_OK;
}

// ---------------------------------------------------------------------------
// Core / CPU identity stubs
// ---------------------------------------------------------------------------

/// The system handler references these for its GET_CORE_DEVICE_ID / GET_CPU_ID
/// opcodes. Constant values suffice for the host tests, which do not exercise
/// those opcodes (the sync end-to-end test only drives SYNC_PROBE / SYNC_FINAL).
inline uint32_t HAL_GetDEVID() { return 0u; }
inline uint32_t HAL_GetREVID() { return 0u; }
inline uint32_t HAL_GetUIDw0() { return 0u; }
inline uint32_t HAL_GetUIDw1() { return 0u; }
inline uint32_t HAL_GetUIDw2() { return 0u; }

#endif // MAIN_H
