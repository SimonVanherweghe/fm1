// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "esphome/core/component.h"
#include "esphome/components/button/button.h"
#include "esphome/components/event/event.h"
#include "esphome/components/number/number.h"
#include "esphome/components/text/text.h"
#include "esphome/components/text_sensor/text_sensor.h"

namespace esphome::fm1 {

class Knob final : public number::Number {
 public:
  int index{0};

 protected:
  void control(float value) override;
};
class ScreenText final : public text::Text {
 protected:
  void control(const std::string &value) override;
};
class Tune final : public button::Button {
 public:
  void set_tune(int n) { this->n_ = n; }

 protected:
  void press_action() override;
  int n_{1};
};

class FM1 final : public Component {
 public:
  void setup() override;
  void set_keys(event::Event *e) { this->keys_ = e; }
  void set_buttons(event::Event *e) { this->buttons_ = e; }
  void set_chord(text_sensor::TextSensor *s) { this->chord_ = s; }
  void set_text(ScreenText *t) { this->text_ = t; }
  void set_knob(int i, Knob *k) {
    k->index = i;
    this->knobs_[i] = k;
  }
  void key(int k);
  void button(int b);
  void knob(int i, int value);
  void chord(const char *name);

 protected:
  event::Event *keys_{nullptr}, *buttons_{nullptr};
  text_sensor::TextSensor *chord_{nullptr};
  ScreenText *text_{nullptr};
  Knob *knobs_[4]{};
};

extern FM1 *global_fm1;  // NOLINT

}  // namespace esphome::fm1
