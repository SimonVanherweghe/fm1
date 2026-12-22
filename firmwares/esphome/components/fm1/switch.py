# SPDX-License-Identifier: GPL-3.0-only
import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv

from . import CONF_FM1_ID, HUB, fm1_ns

Symphony = fm1_ns.class_("Symphony", switch.Switch)
CONFIG_SCHEMA = switch.switch_schema(Symphony, default_restore_mode="DISABLED").extend(HUB)


async def to_code(config):
    var = await switch.new_switch(config)
    cg.add((await cg.get_variable(config[CONF_FM1_ID])).set_symphony(var))
