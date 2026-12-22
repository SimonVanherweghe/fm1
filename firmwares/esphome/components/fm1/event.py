# SPDX-License-Identifier: GPL-3.0-only
import esphome.codegen as cg
from esphome.components import event
import esphome.config_validation as cv
from esphome.const import CONF_TYPE

from . import CONF_FM1_ID, HUB

# the types, in the order of esph.h's numbers: the keys F3 .. G5, the buttons as plat.h's B_*
NAMES = ["c", "c#", "d", "d#", "e", "f", "f#", "g", "g#", "a", "a#", "b"]
KEYS = [f"{NAMES[n % 12]}{n // 12 - 1}" for n in range(53, 80)]
BUTTONS = ["fx", "sel", "env", "lfo", "edit", "glo", "home", "save", "arp", "seq", "play", "rec", "oct-", "oct+"]
TYPES = {"keys": KEYS, "buttons": [b for b in BUTTONS if b != "glo"]}   # (GLO opens the FM-1's own Wi-Fi page)

CONFIG_SCHEMA = event.event_schema(event.Event).extend(
    {cv.Required(CONF_TYPE): cv.one_of(*TYPES, lower=True)}).extend(HUB)


async def to_code(config):
    var = await event.new_event(config, event_types=TYPES[config[CONF_TYPE]])
    hub = await cg.get_variable(config[CONF_FM1_ID])
    cg.add(getattr(hub, "set_" + config[CONF_TYPE])(var))
