# SPDX-License-Identifier: GPL-3.0-only
import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv

from . import HUB, fm1_ns

Tune = fm1_ns.class_("Tune", button.Button)
CONF_TUNE = "tune"
CONFIG_SCHEMA = button.button_schema(Tune).extend({cv.Required(CONF_TUNE): cv.int_range(1, 2)}).extend(HUB)


async def to_code(config):
    var = await button.new_button(config)
    cg.add(var.set_tune(config[CONF_TUNE]))
