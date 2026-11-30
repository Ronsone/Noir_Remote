"""Mouse on the TV: the remote's touchpad screen moves the TV's cursor (as LG's Magic Remote does).

The remote sends noir_remote.pointer (dx, dy, scroll, click) a few dozen times a second while you drag. NOIR Remote
passes it to the TV through Home Assistant's own TV integration - no pairing, no Bluetooth. Supported now: LG webOS
(webostv: aiowebostv's pointer input). Another brand = one more branch in send().
"""
from __future__ import annotations

import logging

from homeassistant.core import HomeAssistant
from homeassistant.helpers import entity_registry as er

_LOGGER = logging.getLogger(__name__)
_warned: set[str] = set()


def _entry(hass: HomeAssistant, entity: str):
    """The config entry of the TV's media_player, or None."""
    ent = er.async_get(hass).async_get(entity) if entity else None
    return hass.config_entries.async_get_entry(ent.config_entry_id) if ent and ent.config_entry_id else None


def supported(hass: HomeAssistant, entity: str) -> bool:
    """True when this TV can show a mouse cursor from NOIR (the remote then offers its touchpad screen)."""
    e = _entry(hass, entity)
    return e is not None and e.domain == "webostv"


async def send(hass: HomeAssistant, entity: str, dx: int = 0, dy: int = 0, scroll: int = 0, click: bool = False) -> None:
    client = _client(hass, entity)
    if client is None:
        return
    try:
        if dx or dy:
            await client.move(int(dx), int(dy))
        if scroll:
            await client.scroll(0, int(scroll))
        if click:
            await client.click()
        _warned.discard("send-error")
    except Exception as err:  # noqa: BLE001 - TV off or not connected: the next move tries again
        _warn("send-error", "NOIR mouse: the TV did not take it: %s", err)


async def text(hass: HomeAssistant, entity: str, text: str = "", enter: bool = False, delete: int = 0) -> None:
    """The remote's keyboard screen -> the TV's on-screen keyboard (a search box must be open on the TV)."""
    client = _client(hass, entity)
    if client is None:
        return
    try:
        if delete:
            await client.request("com.webos.service.ime/deleteCharacters", {"count": int(delete)})
        if text:
            await client.request("com.webos.service.ime/insertText", {"text": text, "replace": 0})
        if enter:
            await client.request("com.webos.service.ime/sendEnterKey")
        _warned.discard("text-error")
    except Exception as err:  # noqa: BLE001 - no text box open on the TV, or the TV is off
        _warn("text-error", "NOIR keyboard: the TV did not take it (is a text box open?): %s", err)


def _client(hass: HomeAssistant, entity: str):
    """The LG client behind the TV's media_player, or None (with a warning once)."""
    e = _entry(hass, entity)
    if e is None or e.domain != "webostv":
        _warn(entity or "none", "NOIR mouse/keyboard: %s is not an LG webOS TV - this works with LG webOS for now", entity or "no TV chosen")
        return None
    rd = getattr(e, "runtime_data", None)
    client = getattr(rd, "client", rd)   # newer Home Assistant: a coordinator with .client; older: the client itself
    if client is None:
        _warn("no-client", "NOIR mouse/keyboard: the LG integration has no connection to %s (is the TV on?)", entity)
    return client


def _warn(key: str, msg: str, *args) -> None:
    """Once until it works again: visible under Settings > System > Logs without flooding them."""
    if key not in _warned:
        _warned.add(key)
        _LOGGER.warning(msg, *args)
