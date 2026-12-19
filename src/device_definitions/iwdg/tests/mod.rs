// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

use crate::device_definitions::iwdg::{Iwdg, DEFAULT_LSI_HZ, MAX_RELOAD, VALID_PRESCALERS};

fn iwdg(prescaler: u32, reload: u32) -> Iwdg {
    Iwdg::new("hiwdg".to_string(), prescaler, reload, DEFAULT_LSI_HZ)
}

/// The example project's configuration (prescaler 32, reload 293) is valid
/// and times out after 294 ms at the nominal 32 kHz LSI.
#[test]
fn t1() {
    let w = iwdg(32, 293);
    assert!(w.is_valid().is_ok());
    assert_eq!(w.id(), "hiwdg");
    assert_eq!(w.prescaler(), 32);
    assert_eq!(w.reload(), 293);
    assert_eq!(w.lsi_hz(), DEFAULT_LSI_HZ);
    assert_eq!(w.nominal_timeout_ms(), 294);
}

/// The timeout formula matches the reference manual's table end points:
/// 0.125 ms at /4 reload 0 (rounds to 0) and 512 ms at /4 reload 4095;
/// 32768 ms at /256 reload 4095.
#[test]
fn t2() {
    assert_eq!(iwdg(4, 0).nominal_timeout_ms(), 0);
    assert_eq!(iwdg(4, MAX_RELOAD).nominal_timeout_ms(), 512);
    assert_eq!(iwdg(256, MAX_RELOAD).nominal_timeout_ms(), 32_768);
    // Rounds to the nearest ms: /8 reload 2 = 0.75 ms -> 1 ms.
    assert_eq!(iwdg(8, 2).nominal_timeout_ms(), 1);
    // A non-default LSI frequency scales the result: /32 reload 199 at 40 kHz = 160 ms.
    assert_eq!(Iwdg::new("hiwdg".to_string(), 32, 199, 40_000).nominal_timeout_ms(), 160);
}

/// Every hardware prescaler is accepted; anything else is rejected.
#[test]
fn t3() {
    for p in VALID_PRESCALERS {
        assert!(iwdg(p, 100).is_valid().is_ok(), "prescaler {} should be valid", p);
    }
    for p in [0u32, 1, 2, 3, 5, 12, 512] {
        assert!(iwdg(p, 100).is_valid().is_err(), "prescaler {} should be rejected", p);
    }
}

/// The reload must fit the 12-bit register; the handle and LSI frequency
/// must be set.
#[test]
fn t4() {
    assert!(iwdg(32, MAX_RELOAD).is_valid().is_ok());
    assert!(iwdg(32, MAX_RELOAD + 1).is_valid().is_err());
    assert!(Iwdg::new(String::new(), 32, 293, DEFAULT_LSI_HZ).is_valid().is_err());
    assert!(Iwdg::new("hiwdg".to_string(), 32, 293, 0).is_valid().is_err());
}

/// The LSI tolerance moves the timeout: the example configuration spans
/// 200..553 ms over the STM32F4's 17..47 kHz LSI range. The init function
/// name follows the handle.
#[test]
fn t5() {
    let w = iwdg(32, 293);
    assert_eq!(w.timeout_ms_at(47_000), 200);
    assert_eq!(w.timeout_ms_at(17_000), 553);
    assert_eq!(w.init_fn(), "MX_IWDG_Init");
    assert_eq!(Iwdg::new("hiwdg1".to_string(), 32, 293, DEFAULT_LSI_HZ).init_fn(), "MX_IWDG1_Init");
}
