# SPDX-License-Identifier: GPL-3.0-only
import esphome.codegen as cg
from esphome.components import text

from . import CONF_FM1_ID, HUB, fm1_ns

ScreenText = fm1_ns.class_("ScreenText", text.Text)
CONFIG_SCHEMA = text.text_schema(ScreenText).extend(HUB)


async def to_code(config):
    var = await text.new_text(config, min_length=0, max_length=120)
    cg.add((await cg.get_variable(config[CONF_FM1_ID])).set_text(var))
