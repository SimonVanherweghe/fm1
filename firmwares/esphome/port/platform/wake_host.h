// SPDX-License-Identifier: GPL-3.0-only
// FM-1: one loop and no threads, so a wake is only the flag.
#pragma once
#include "esphome/core/defines.h"
#include "esphome/core/hal.h"
namespace esphome {
inline void wake_loop_threadsafe() { wake_request_set(); }
inline void wake_scheduler_threadsafe() {}
inline void wake_loop_any_context() { wake_request_set(); }
inline void wake_setup() {}
inline void wake_drain_notifications() {}
namespace internal {
// ESPHome would sleep here until its next work. The FM-1's main loop has more to do: esph_loop returns instead.
inline void wakeable_delay(uint32_t) {}
}  // namespace internal
}  // namespace esphome
