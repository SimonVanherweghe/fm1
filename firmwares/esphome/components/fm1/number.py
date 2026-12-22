# SPDX-License-Identifier: GPL-3.0-only
import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv

from . import CONF_FM1_ID, HUB, fm1_ns

Knob = fm1_ns.class_("Knob", number.Number)
CONF_KNOB = "knob"
CONFIG_SCHEMA = number.number_schema(Knob).extend({cv.Required(CONF_KNOB): cv.int_range(1, 4)}).extend(HUB)


async def to_code(config):
    var = await number.new_number(config, min_value=0, max_value=100, step=1)
    cg.add((await cg.get_variable(config[CONF_FM1_ID])).set_knob(config[CONF_KNOB] - 1, var))
