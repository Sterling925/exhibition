// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

#ifndef DEVICE_REGISTRY_H
#define DEVICE_REGISTRY_H

/// @file device_registry.h
/// @brief Entry points into the auto-generated RemoteTerminal.
/// @details
/// Call `init_rt()` once at startup after the HAL is initialized.
/// Call `tick_rt()` from the main loop (or a timer task) as often
/// as you can afford; each call advances the RT state machine by
/// at most one step. Both are non-blocking.

#ifdef __cplusplus
extern "C" {
#endif

void init_rt();
void tick_rt();

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
class RemoteTerminal;

/// @brief Optional user hook, called once at the end of `init_rt()`,
///        after every generated handler is registered.
/// @details Define it in your own source file (outside the generated
///          folders, so regeneration never touches it) to register extra
///          ISubAddressHandler instances on unused sub-addresses, e.g.
///          `rt.register_handler(30, &my_handler, kMyServiceHash);`.
///          `device_registry.cpp` provides an empty weak default, so a
///          project that does not define it is unaffected.
void rt_user_init(RemoteTerminal& rt);
#endif

#endif // DEVICE_REGISTRY_H
