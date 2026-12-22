# SPDX-License-Identifier: GPL-3.0-only
"""The FM-1 itself as an ESPHome component: its keys, buttons, knobs, chord, screen text and tunes."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

fm1_ns = cg.esphome_ns.namespace("fm1")
FM1 = fm1_ns.class_("FM1", cg.Component)
CONF_FM1_ID = "fm1_id"
HUB = cv.Schema({cv.GenerateID(CONF_FM1_ID): cv.use_id(FM1)})

CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(FM1)}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    await cg.register_component(cg.new_Pvariable(config[CONF_ID]), config)
