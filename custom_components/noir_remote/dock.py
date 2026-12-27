"""The NOIR Dock (firmware/noir-dock.yaml): an always-on infrared + 433 MHz sender next to the TV.

The remote and the wall panel send their TV keys straight to the dock over ESP-NOW (fast, works while Home Assistant
restarts); if the dock does not answer they ask Home Assistant, which calls the dock's ESPHome action. Voice goes
through Home Assistant. What a device needs to reach the dock - its MAC and a token - comes with its configuration;
the dock gets the same token (action noir_dock_setup) and ignores ESP-NOW packets without it.
"""
from __future__ import annotations

import hashlib

from homeassistant.core import HomeAssistant
from homeassistant.helpers import device_registry as dr

ESPHOME = "esphome"
SUFFIX = "_noir_ir_nec"   # an ESPHome device with this action is a NOIR Dock
VIA = ("remote", "dock")   # one sender: both at once garble the frame at the TV


def token(key: str) -> int:
    """A 31-bit number from the NOIR key: the remote, the wall panel and the dock share it, nobody else knows it."""
    return int.from_bytes(hashlib.sha256(f"noir-dock:{key}".encode()).digest()[:4], "big") & 0x7FFFFFFF


def find(hass: HomeAssistant) -> dict:
    """The first NOIR Dock: {"slug": "noir_dock", "mac": "AA:BB:..."} - or {} when there is none."""
    for svc in hass.services.async_services().get(ESPHOME, {}):
        if not svc.endswith(SUFFIX):
            continue
        slug = svc[: -len(SUFFIX)]
        mac = ""
        for entry in hass.config_entries.async_entries(ESPHOME):   # ESPHome: unique_id = the device's MAC
            if str(entry.data.get("device_name", "")).replace("-", "_") == slug:
                mac = str(entry.unique_id or "")
                for dev in dr.async_entries_for_config_entry(dr.async_get(hass), entry.entry_id):
                    mac = next((c[1] for c in dev.connections if c[0] == dr.CONNECTION_NETWORK_MAC), mac)
        return {"slug": slug, "mac": mac.upper() if mac.count(":") == 5 else ""}
    return {}


def block(hass: HomeAssistant, key: str, via: str) -> dict:
    """What a NOIR device gets in its configuration: where the dock is and which way the infrared goes."""
    d = find(hass)   # also with "remote only": a remote in Eco mode talks to Home Assistant through the dock (ESP-NOW)
    if not d:
        return {}
    return {"mac": d["mac"], "token": token(key), "via": via, "svc": f"{ESPHOME}.{d['slug']}{SUFFIX}"}


async def send_nec(hass: HomeAssistant, address: int, command: int) -> bool:
    """Send one NEC code through the dock (voice). False when there is no dock."""
    d = find(hass)
    if not d:
        return False
    await hass.services.async_call(ESPHOME, f"{d['slug']}{SUFFIX}", {"address": address, "command": command, "repeats": 0},
                                   blocking=True)
    return True
