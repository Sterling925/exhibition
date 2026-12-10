<!--
SPDX-License-Identifier: MIT OR Apache-2.0
SPDX-FileCopyrightText: 2026 https://github.com/Sterling925
-->

# Integrating `exhibition_rt` into an STM32CubeIDE project

This guide was auto-generated alongside the rest of `exhibition_rt/` and references the actual transport and devices you selected.

## 1. What this is

The Remote Terminal (RT) is a single-threaded, polling-based slave that listens on **USB_OTG_FS** as a USB CDC virtual COM port (USB FS). Once the board enumerates, the host operating system exposes the link as a standard serial device — `/dev/ttyACM*` on Linux, `COMx` on Windows — so the BC side can drive it through its normal serial transport. There is no RTOS dependency: the RT advances one step per call to `tick_rt()` and returns immediately if there is nothing to do.

API fingerprint for this build: `0xCA468F41`. The BC can read this back over the wire via the system handler to confirm both sides agree on the device layout.

Every sub-address (including the system handler) also answers a universal command, opcode `0x00` (`GET_SERVICE_HASH`), returning a per-service API hash over just that service's command vocabulary. When the global fingerprint check fails, the BC's `verify_service_hashes()` reads each sub-address's hash to pinpoint which device handler diverged.

## 2. Devices registered

| Sub-address | Kind | Instance | Label |
|------------:|------|----------|-------|
| 1 | System | `g_system_handler` | reserved (fingerprint / device count) |
| 2 | ADC | `g_adc_hadc1_ch1` | MyAdc |
| 3 | ADC | `g_adc_hadc1_ch11` | PC1 |
| 4 | ADC | `g_adc_hadc1_ch8` | PB0 |
| 5 | ADC | `g_adc_hadc1_ch9` | PB1 |
| 6 | ADC | `g_adc_hadc2_ch14` | PC4 |
| 7 | ADC | `g_adc_hadc2_ch15` | PC5 |
| 8 | CAN | `g_can_hcan1` | CAN1 |
| 9 | DAC | `g_dac_hdac_ch1` | PA4 |
| 10 | GPIO input | `g_gpio_in_bank_A` | GPIO input bank A |
| 11 | GPIO input | `g_gpio_in_bank_B` | GPIO input bank B |
| 12 | GPIO input | `g_gpio_in_bank_D` | GPIO input bank D |
| 13 | GPIO input | `g_gpio_in_bank_E` | GPIO input bank E |
| 14 | GPIO output | `g_gpio_out_bank_C` | GPIO output bank C |
| 15 | GPIO output | `g_gpio_out_bank_D` | GPIO output bank D |
| 16 | GPIO output | `g_gpio_out_bank_E` | GPIO output bank E |
| 17 | PWM | `g_pwm_htim3_ch1` | PB4 |
| 18 | PWM | `g_pwm_htim3_ch2` | PB5 |
| 19 | RTC | `g_rtc` | RTC |
| 20 | SPI | `g_spi_hspi1` | SPI1 |
| 21 | UART | `g_uart_huart2` | USART2 |

## 3. STM32CubeMX prerequisites

Before integrating, confirm the following in your `.ioc` (open in STM32CubeMX and regenerate code if you change anything):

- **USB_OTG_FS** is enabled with the USB middleware configured as a CDC device class for FS (the matching CubeMX entry is `USB_DEVICE.CLASS_NAME_FS = CDC`).
- `MX_USB_DEVICE_Init()` is called from the generated `main` before the main loop.
- The USB peripheral clock source is set to 48 MHz (HSI48, the PLL Q output, or `MSI` on L4 — CubeMX flags the right option). CDC will silently fail to enumerate if this is wrong.
- You will install a small hook in the CubeMX-generated `USB_DEVICE/App/usbd_cdc_if.c` to forward received bytes to the RT — see section 5a below.
- **SysTick** is running so `HAL_GetTick()` returns a monotonically-increasing millisecond count. This is the default for CubeMX projects; do not disable it.
- Every peripheral listed in section 2 above is enabled in the `.ioc` and the CubeMX-generated HAL handle (`hadc1`, `htim2`, etc.) matches the name baked into `device_registry.cpp`. If you rename a peripheral, re-run `exhibition` against the updated `.ioc`.

## 4. Pick up the new files in STM32CubeIDE

Generated headers live under `Core/Inc/rt/` and generated implementations live under `Core/Src/rt/`. Both locations are already covered by a CubeMX-generated project's default include path and source folders, so no *Paths and Symbols* configuration is required.

1. Right-click the project in the *Project Explorer* and choose *Refresh* (or press **F5**) so the indexer notices the new files.
2. *Project → Clean...* and then rebuild. CubeIDE should compile every `Core/Src/rt/**/*.cpp` automatically.

Every internal `#include` between the generated files uses the form `"rt/<area>/<file>.h"`, resolved through the default `Core/Inc` include path.

**C / C++ note:** the RT is C++. STM32CubeMX defaults to C (`main.c`). If your project has not been switched to C++ yet, either rename `main.c` to `main.cpp` (and right-click the project → *Convert to C++*) or keep `main.c` and include `"rt/device_registry.h"` from C — the entry points are already declared with C linkage on the RT side via `device_registry.h`.

**C++ standard:** build the project as **C++17** (or later). The generated RT uses `if constexpr`, a C++17 feature; under an older standard the compiler emits a `-Wc++17-extensions` warning and rejects it outright with `-pedantic-errors`. In STM32CubeIDE this is *Project → Properties → C/C++ Build → Settings → Tool Settings → MCU G++ Compiler → General → Language standard* → **GNU C++17 (`-std=gnu++17`)** (or ISO C++17); *Apply and Close* and rebuild.

## 5. Wire `init_rt()` and `tick_rt()` into `main.cpp`

Exhibition normally does this for you: at the end of generation it inserts the three lines below into your `main.c` (or `main.cpp`), each inside its *USER CODE* fence, and skips any that are already present. The steps here are the manual fallback for when your `main.c` lives somewhere exhibition did not find it, or a USER CODE region is missing. The lines belong inside the *USER CODE* fences so they survive CubeMX regeneration:

```cpp
/* USER CODE BEGIN Includes */
#include "rt/device_registry.h"
/* USER CODE END Includes */

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USB_DEVICE_Init();   // and the other MX_*_Init() calls CubeMX generated
    /* ...other MX_*_Init() calls... */

    /* USER CODE BEGIN 2 */
    init_rt();
    /* USER CODE END 2 */

    while (1)
    {
        /* USER CODE BEGIN 3 */
        tick_rt();
        /* USER CODE END 3 */
    }
}
```

Call `tick_rt()` as often as you can afford. It is non-blocking and returns immediately when the transport has no pending bytes; long stretches between calls translate directly into request latency on the bus.

`tick_rt()` also carries out the two RT-initiated resets: the BC's `soft_reset()`, and the communication watchdog. Once the BC calls `comms_watchdog_enable(limit_ms)`, it must send some command at least once every `limit_ms`; if it goes silent for longer (process ended, cable pulled), `tick_rt()` calls `HAL_NVIC_SystemReset()` so every peripheral returns to its power-on / `.ioc` default state instead of holding the last commanded one. `comms_watchdog_disable()` ends the requirement, and a reset always comes back with the watchdog disabled. The check only runs inside `tick_rt()`, so it cannot catch a main loop or handler that hangs; the independent watchdog below covers that.

### Independent watchdog (IWDG)

The `.ioc` enables the IWDG (`hiwdg`, prescaler 32, reload 293), so it times out after about **294 ms** at the nominal 32000 Hz LSI. CubeMX's `MX_IWDG_Init()` starts it during boot; the generated code keeps it fed:

- `init_rt()` freezes it while a debugger halts the core, so stopping at a breakpoint does not reset the board, and refreshes it once so the main loop starts with a full window.
- `tick_rt()` refreshes it on every call. If the main loop stops calling `tick_rt()` (an endless loop, a HardFault, `Error_Handler()`), the refresh stops and the IWDG resets the MCU, returning every peripheral to its power-on / `.ioc` default state.

This places three rules on your code:

1. **Keep every gap between `tick_rt()` calls well under the timeout.** The LSI is an RC oscillator with a wide tolerance; on the STM32F4 it runs anywhere from 17 to 47 kHz, which puts this configuration's real timeout between 200 and 553 ms (check your datasheet for other families). Plan around the short end. The RT itself blocks for at most one handler call per tick, and the UART and SPI handlers wait up to 50 ms.
2. **Start it last.** Once started, the IWDG cannot be stopped except by a reset. Keep `MX_IWDG_Init` at the bottom of CubeMX's init list (Project Manager > Advanced Settings) so slow inits, such as an RTC waiting for its LSE crystal, do not count against the first window. Exhibition checks `main.c` for this and warns in `api/generation_report.md`.
3. **Refresh it during your own long operations.** If your code runs something longer than the timeout between `tick_rt()` calls (a flash erase, a slow bus transfer), call `HAL_IWDG_Refresh(&hiwdg)` during it.

The IWDG and the communication watchdog are independent: the IWDG resets the MCU when the RT itself stops running, the communication watchdog when the BC stops talking. The IWDG is refreshed whether or not the BC is connected.

## 5a. Install the USB CDC receive hook

The CubeMX USB CDC middleware delivers received bytes through a callback in `USB_DEVICE/App/usbd_cdc_if.c` named `CDC_Receive_FS`. The generated `device_registry.cpp` exports a C-linkage forwarder `exhibition_usb_rx(buf, len)` that pushes the bytes into the RT's ring buffer; you need to call it from `CDC_Receive_FS` so the bytes actually reach the scheduler.

Open `USB_DEVICE/App/usbd_cdc_if.c`, locate the function below, and add the two lines marked NEW inside the existing `USER CODE BEGIN 6` fence (so they survive CubeMX regeneration):

```c
static int8_t CDC_Receive_FS(uint8_t* Buf, uint32_t* Len)
{
  /* USER CODE BEGIN 6 */
  extern void exhibition_usb_rx(uint8_t const* buf, uint32_t len); /* NEW */
  exhibition_usb_rx(Buf, *Len);                                    /* NEW */
  USBD_CDC_SetRxBuffer(&hUsbDeviceFS, &Buf[0]);
  USBD_CDC_ReceivePacket(&hUsbDeviceFS);
  return (USBD_OK);
  /* USER CODE END 6 */
}
```

Place the `exhibition_usb_rx(...)` call **before** `USBD_CDC_ReceivePacket(...)` so the next OUT transfer is re-armed promptly — the hook only copies bytes into a ring buffer, so the time it spends in the callback is negligible.

## 6. Verify the integration end-to-end

Your generated devices include a GPIO output (`OTG_FS_PowerSwitchOn`, on bank sub-address 14). Use it as the smoke test:

1. Build and flash the firmware.
2. On the host side, build the BC project that was generated in the sibling `exhibition_bc/` folder (`cmake --preset Debug && cmake --build --preset Debug` in that directory).
3. Plug the board's **USB_OTG_FS** USB cable into the host. Once the board enumerates as a CDC device, run `./exhibition_bc /dev/ttyACM0 115200` (Linux) or `./exhibition_bc.exe COM7 115200` (Windows) — the baud argument is required by the BC even though USB CDC ignores it.
4. The relevant lines in `main.cpp` are:

```cpp
client.gpio_PC0.set();    // drives OTG_FS_PowerSwitchOn high
client.gpio_PC0.clear();  // drives OTG_FS_PowerSwitchOn low
```

5. Confirm the LED tied to **OTG_FS_PowerSwitchOn** toggles. If it does, the wire protocol, transport, scheduler, and your `tick_rt()` call site are all correct.

If the BC reports timeouts instead of `Status::Ok`, the most common causes are: `init_rt()` not being called (no handler registered), `tick_rt()` not being called from the main loop (no scheduler progress), or the host opening the wrong /dev/ttyACM* or COM port, or the `exhibition_usb_rx` hook not being installed in `usbd_cdc_if.c`.

## 7. Where to learn more

See [`communication/README.md`](communication/README.md) (shipped in this same folder) for the wire protocol details: message-header layout, CRC-16 (MODBUS) coverage, the `RemoteTerminal` / `BusController` APIs, and the configuration constants you can tune for your platform.
