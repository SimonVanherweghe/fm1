# SPDX-License-Identifier: GPL-3.0-only
import esphome.codegen as cg
from esphome.components import text_sensor

from . import CONF_FM1_ID, HUB

CONFIG_SCHEMA = text_sensor.text_sensor_schema().extend(HUB)


async def to_code(config):
    var = await text_sensor.new_text_sensor(config)
    cg.add((await cg.get_variable(config[CONF_FM1_ID])).set_chord(var))
