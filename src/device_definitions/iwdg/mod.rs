// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

//! Definition for the on-chip independent watchdog (IWDG).
//!
//! The IWDG is not a bus device: it gets no sub-address and adds nothing to
//! the wire API. When the CubeMX project enables it, CubeMX's own
//! `MX_IWDG_Init()` starts it during boot, and the generated RT keeps it fed
//! by refreshing it once per `tick_rt()` pass. A main loop that stops
//! calling `tick_rt()` (an endless loop, a HardFault, `Error_Handler()`)
//! stops the refresh and the IWDG resets the MCU.
//!
//! The IWDG counts down from `reload` at `f_LSI / prescaler`, so its timeout
//! is `prescaler * (reload + 1) / f_LSI`. The LSI is an RC oscillator with a
//! wide tolerance (17–47 kHz on the STM32F4), so the nominal figure computed
//! here is only the centre of the real range.

#[cfg(test)]
mod tests;


/// Prescaler dividers the IWDG accepts (`IWDG_PRESCALER_4` .. `_256`).
pub const VALID_PRESCALERS: [u32; 7] = [4, 8, 16, 32, 64, 128, 256];

/// Largest value the 12-bit reload register holds.
pub const MAX_RELOAD: u32 = 0x0FFF;

/// CubeMX defaults, used when the `.ioc` omits a parameter (it only lists
/// parameters the user changed).
pub const DEFAULT_PRESCALER: u32 = 4;
pub const DEFAULT_RELOAD: u32 = MAX_RELOAD;
pub const DEFAULT_LSI_HZ: u32 = 32_000;


/// The IWDG configuration extracted from a CubeMX `.ioc` file.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Iwdg {
    /// HAL handle identifier, e.g. `"hiwdg"`.
    id: String,
    /// Counter clock divider (4..=256, a power of two).
    prescaler: u32,
    /// Down-counter reload value (0..=4095).
    reload: u32,
    /// Nominal LSI frequency the project was configured for (`RCC.LSI_VALUE`).
    lsi_hz: u32,
}

impl Iwdg {
    /// Create an `Iwdg` with the given handle and configuration. Call
    /// [`is_valid`](Self::is_valid) before using it.
    pub fn new(id: String, prescaler: u32, reload: u32, lsi_hz: u32) -> Self {
        Iwdg { id, prescaler, reload, lsi_hz }
    }

    /// HAL handle identifier, e.g. `"hiwdg"`.
    pub fn id(&self) -> &str {
        &self.id
    }

    /// Counter clock divider.
    pub fn prescaler(&self) -> u32 {
        self.prescaler
    }

    /// Down-counter reload value.
    pub fn reload(&self) -> u32 {
        self.reload
    }

    /// Nominal LSI frequency in Hz.
    pub fn lsi_hz(&self) -> u32 {
        self.lsi_hz
    }

    /// Timeout at the nominal LSI frequency, rounded to the nearest
    /// millisecond: `prescaler * (reload + 1) / f_LSI`. Only meaningful for
    /// a configuration that passes [`is_valid`](Self::is_valid).
    pub fn nominal_timeout_ms(&self) -> u32 {
        self.timeout_ms_at(self.lsi_hz)
    }

    /// Timeout if the LSI actually runs at `lsi_hz`, rounded to the nearest
    /// millisecond. Used to show how far the LSI tolerance moves the timeout.
    pub fn timeout_ms_at(&self, lsi_hz: u32) -> u32 {
        let lsi = u64::from(lsi_hz.max(1));
        let ticks = u64::from(self.prescaler) * (u64::from(self.reload) + 1) * 1000;
        ((ticks + lsi / 2) / lsi) as u32
    }

    /// Name of the CubeMX init function that starts this watchdog, e.g.
    /// `MX_IWDG_Init` for `hiwdg` or `MX_IWDG1_Init` for `hiwdg1`.
    pub fn init_fn(&self) -> String {
        format!("MX_{}_Init", self.id.trim_start_matches('h').to_ascii_uppercase())
    }

    /// Validate the configuration: a non-empty handle, a prescaler the
    /// hardware supports, a reload that fits the 12-bit register, and a
    /// non-zero LSI frequency.
    pub fn is_valid(&self) -> Result<(), String> {
        if self.id.is_empty() {
            return Err("Iwdg: handle id must not be empty".to_string());
        }
        if !VALID_PRESCALERS.contains(&self.prescaler) {
            return Err(format!(
                "Iwdg: prescaler {} is not one of {:?}",
                self.prescaler, VALID_PRESCALERS,
            ));
        }
        if self.reload > MAX_RELOAD {
            return Err(format!(
                "Iwdg: reload {} exceeds the 12-bit maximum {}",
                self.reload, MAX_RELOAD,
            ));
        }
        if self.lsi_hz == 0 {
            return Err("Iwdg: LSI frequency must not be zero".to_string());
        }
        Ok(())
    }
}
