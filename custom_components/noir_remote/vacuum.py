"""Vacuum: what the standard vacuum entity does not have - the battery (newer integrations give it its own sensor) and
cleaning one room (every brand its own action). Brand knowledge lives here, not in the firmware."""
from __future__ import annotations

import logging

from homeassistant.core import HomeAssistant, State
from homeassistant.helpers import entity_registry as er

_LOGGER = logging.getLogger(__name__)


def battery(hass: HomeAssistant, st: State) -> int:
    """Battery % of the vacuum: its battery_level attribute, else a battery sensor on the same device; -1 = unknown."""
    lvl = st.attributes.get("battery_level")
    if isinstance(lvl, (int, float)):
        return int(lvl)
    reg = er.async_get(hass)
    ent = reg.async_get(st.entity_id)
    if ent is None or ent.device_id is None:
        return -1
    for e in er.async_entries_for_device(reg, ent.device_id):
        if e.domain == "sensor" and (e.device_class or e.original_device_class) == "battery":
            s = hass.states.get(e.entity_id)
            try:
                return int(float(s.state)) if s else -1
            except ValueError:
                return -1
    return -1


# brand integration -> (action, data with the room number)
ROOM_ACTIONS = {
    "dreame_vacuum": ("dreame_vacuum", "vacuum_clean_segment", lambda seg: {"segments": [seg]}),
    "xiaomi_miio": ("xiaomi_miio", "vacuum_clean_segment", lambda seg: {"segments": [seg]}),
    "roborock": ("vacuum", "send_command", lambda seg: {"command": "app_segment_clean", "params": [seg]}),
}


async def clean_room(hass: HomeAssistant, entity: str, seg: int) -> None:
    ent = er.async_get(hass).async_get(entity) if entity else None
    platform = ent.platform if ent else ""
    act = ROOM_ACTIONS.get(platform)
    if act is None:
        _LOGGER.warning("NOIR vacuum: cleaning one room is not known for %s (%s) - use a script for that room in the "
                        "NOIR Builder", entity or "no vacuum chosen", platform or "?")
        return
    domain, service, data = act
    if not hass.services.has_service(domain, service):
        _LOGGER.warning("NOIR vacuum: %s.%s is not available", domain, service)
        return
    await hass.services.async_call(domain, service, {"entity_id": entity, **data(seg)}, blocking=False)
