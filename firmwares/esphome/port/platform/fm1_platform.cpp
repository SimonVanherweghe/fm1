// SPDX-License-Identifier: GPL-3.0-only
// ESPHome's platform layer on the FM-1: what components/host does on a computer. Time, random numbers and the MAC
// come from the app (esph.h); preferences are not kept yet.
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/wake.h"
#include "esphome/components/host/preferences.h"
#include "esphome/components/logger/logger.h"
#include "esphome/components/api/api_server.h"
#include "esph.h"

void setup();
void loop();
extern "C" void esph_net_start();
extern "C" void esph_net_loop();

namespace esphome {

volatile uint8_t g_wake_requested{0};  // NOLINT

uint64_t millis_64() { return fm1p_us() / 1000u; }
uint32_t millis() { return static_cast<uint32_t>(millis_64()); }
uint32_t micros() { return static_cast<uint32_t>(fm1p_us()); }
void delayMicroseconds(uint32_t us) {
  const uint64_t end = fm1p_us() + us;
  while (fm1p_us() < end) {
  }
}
void delay(uint32_t ms) { delayMicroseconds(ms * 1000u); }
uint32_t arch_get_cpu_cycle_count() { return micros(); }
void arch_restart() {
  fm1p_die("ESPHOME RESTART");
  for (;;) {
  }
}

bool random_bytes(uint8_t *data, size_t len) {
  fm1p_rand(data, len);
  return true;
}
void get_mac_address_raw(uint8_t *mac) { fm1p_mac(mac); }
// one loop and no threads (as ESPHome's own ESP8266): a lock has nothing to keep out
Mutex::Mutex() {}
Mutex::~Mutex() {}
void Mutex::lock() {}
bool Mutex::try_lock() { return true; }
void Mutex::unlock() {}
InterruptLock::InterruptLock() {}
InterruptLock::~InterruptLock() {}

ESPPreferences *global_preferences;  // NOLINT

namespace host {
static HostPreferences s_preferences;  // NOLINT
HostPreferences *host_preferences;     // NOLINT
HostPreferences *get_preferences() { return &s_preferences; }
void setup_preferences() { host_preferences = global_preferences = &s_preferences; }
void HostPreferences::setup_() { this->setup_complete_ = true; }
bool HostPreferences::sync() { return true; }
bool HostPreferences::reset() { return true; }
ESPPreferenceObject HostPreferences::make_preference(size_t length, uint32_t type, bool in_flash) {
  return ESPPreferenceObject(new HostPreferenceBackend(type));
}
bool HostPreferenceBackend::save(const uint8_t *data, size_t len) const { return true; }
bool HostPreferenceBackend::load(uint8_t *data, size_t len) const { return false; }
bool HostPreferenceBackend::sync() const { return true; }
}  // namespace host

namespace logger {
void Logger::write_msg_(const char *msg, uint16_t len) {}  // the log goes to Home Assistant (the api's), not to a port
void Logger::pre_setup() { global_logger = this; }
}  // namespace logger

}  // namespace esphome

extern "C" void (*const esph_ctors[])(void);  // (port/build_port.py: fm1-base's start-up runs none)
extern "C" void esph_start(void) {
  for (auto f = esph_ctors; *f != nullptr; f++)
    (*f)();
  esphome::host::setup_preferences();
  esph_net_start();
  setup();
}
extern "C" void esph_loop(void) {
  esph_net_loop();
  loop();
}
extern "C" int esph_clients(void) {
  return esphome::api::global_api_server != nullptr && esphome::api::global_api_server->is_connected() ? 1 : 0;
}
