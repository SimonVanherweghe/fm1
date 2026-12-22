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
}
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
