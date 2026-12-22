// SPDX-License-Identifier: GPL-3.0-only
#include "fm1.h"
#include "esph.h"

namespace esphome::fm1 {

FM1 *global_fm1 = nullptr;  // NOLINT

static const char *const KEY[27] = {"f3",  "f#3", "g3",  "g#3", "a3", "a#3", "b3",  "c4", "c#4",
                                    "d4",  "d#4", "e4",  "f4",  "f#4", "g4", "g#4", "a4", "a#4",
                                    "b4",  "c5",  "c#5", "d5",  "d#5", "e5", "f5",  "f#5", "g5"};
static const char *const BUTTON[14] = {"fx",   "sel", "env", "lfo",  "edit", "glo",  "home",
                                       "save", "arp", "seq", "play", "rec",  "oct-", "oct+"};

void FM1::setup() {
  global_fm1 = this;
  for (auto *k : this->knobs_) {
    if (k != nullptr)
      k->publish_state(0);
  }
  if (this->chord_ != nullptr)
    this->chord_->publish_state("");
  if (this->text_ != nullptr)
    this->text_->publish_state("");
  this->symphony(false);
  this->register_service(&FM1::on_lamps_, "huis_lampen", {"namen", "standen", "regelaars", "regelstanden", "zwart"});
  this->register_service(&FM1::on_status_, "huis_status", {"vermogen", "intensiteit", "labels", "waarden"});
}
static void list(int kind, const std::vector<std::string> &names, const std::vector<int32_t> &levels) {
  int i = 0;
  for (const auto &n : names) {
    fm1p_house(kind, i, n.c_str(), static_cast<size_t>(i) < levels.size() ? static_cast<int>(levels[i]) : -1, "");
    i++;
  }
  fm1p_house_n(kind, i);
}
void FM1::on_lamps_(std::vector<std::string> namen, std::vector<int32_t> standen, std::vector<std::string> regelaars,
                    std::vector<int32_t> regelstanden, std::vector<std::string> zwart) {
  list(HL_KNOB, regelaars, regelstanden);
  list(HL_ROOM, zwart, {});
  list(HL_LAMP, namen, standen);
}
void FM1::on_status_(int32_t vermogen, int32_t intensiteit, std::vector<std::string> labels,
                     std::vector<std::string> waarden) {
  int i = 0;
  for (const auto &l : labels) {
    fm1p_house(HL_STATUS, i, l.c_str(), 0, static_cast<size_t>(i) < waarden.size() ? waarden[i].c_str() : "");
    i++;
  }
  fm1p_house_n(HL_STATUS, i);
  fm1p_power(static_cast<int>(vermogen), static_cast<int>(intensiteit));
}
void FM1::house(const char *what, int number, int value) {
  // (api::CustomAPIDevice::fire_homeassistant_event without its std::map, which port/device/cxxrt.cpp has not)
  const std::string v[3] = {what, to_string(number), to_string(value)};
  static const char *const KEY[3] = {"soort", "nummer", "waarde"};
  api::HomeassistantActionRequest r;
  r.service = ProgmemStringRef(StringRef("esphome.fm1_huis"));
  r.is_event = true;
  r.data.init(3);
  for (int i = 0; i < 3; i++) {
    auto &kv = r.data.emplace_back();
    kv.key = ProgmemStringRef(StringRef(KEY[i]));
    kv.value = ProgmemStringRef(StringRef(v[i]));
  }
  api::global_api_server->send_homeassistant_action(r);
}
void FM1::symphony(bool on) {
  if (this->symphony_ != nullptr)
    this->symphony_->publish_state(on);
}
void Symphony::write_state(bool state) { fm1p_symphony(state); }
void FM1::key(int k) {
  if (this->keys_ != nullptr && k >= 0 && k < 27)
    this->keys_->trigger(KEY[k]);
}
void FM1::button(int b) {
  if (this->buttons_ != nullptr && b >= 0 && b < 14)
    this->buttons_->trigger(BUTTON[b]);
}
void FM1::knob(int i, int value) {
  if (i >= 0 && i < 4 && this->knobs_[i] != nullptr)
    this->knobs_[i]->publish_state(value);
}
void FM1::chord(const char *name) {
  if (this->chord_ != nullptr)
    this->chord_->publish_state(name);
}
void Knob::control(float value) {
  fm1p_knob(this->index, static_cast<int>(value + 0.5f));
  this->publish_state(value);
}
void ScreenText::control(const std::string &value) {
  fm1p_text(value.c_str());
  this->publish_state(value);
}
void Tune::press_action() { fm1p_tune(this->n_); }

}  // namespace esphome::fm1

using esphome::fm1::global_fm1;
extern "C" void esph_key(int k, int down) {
  if (global_fm1 != nullptr && down)
    global_fm1->key(k);
}
extern "C" void esph_button(int b) {
  if (global_fm1 != nullptr)
    global_fm1->button(b);
}
extern "C" void esph_knob(int i, int value) {
  if (global_fm1 != nullptr)
    global_fm1->knob(i, value);
}
extern "C" void esph_chord(const char *name) {
  if (global_fm1 != nullptr)
    global_fm1->chord(name);
}
extern "C" void esph_house(int what, int number, int value) {
  static const char *const WHAT[4] = {"hallo", "wit", "zwart", "regelaar"};
  if (global_fm1 != nullptr && what >= 0 && what < 4)
    global_fm1->house(WHAT[what], number, value);
}
extern "C" void esph_symphony(int on) {
  if (global_fm1 != nullptr)
    global_fm1->symphony(on != 0);
}
