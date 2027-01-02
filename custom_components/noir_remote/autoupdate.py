"""Automatic updates (NOIR Builder > Updates > Install by itself): as soon as a new build is out on the chosen channel
(stable or test), Home Assistant installs it on every NOIR device that is online - the wall panel, the dock, a remote
that is awake - after the app: it goes first (follow.py), Home Assistant restarts, then the devices.

Every 10 minutes ESPHome's update entity of each device is asked to check (the device reads its channel's manifest);
when it offers a newer version, it is installed - one device at a time, with its speaker muted meanwhile (with voice
on, the download failed). A remote that sleeps is done the next time it is online."""
from __future__ import annotations

import asyncio
from datetime import timedelta
import logging

from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers.event import async_track_time_interval

from .follow import APP, all_devices, _norm

_LOGGER = logging.getLogger(__name__)
INTERVAL = timedelta(minutes=10)
INSTALL_TIMEOUT = 8 * 60   # s: a 6.5 MB wall panel build over Wi-Fi


def firmware_entities(hass: HomeAssistant, names: list[str]) -> list[str]:
    """ESPHome's update entity of each NOIR device (found through its device: the entity id can differ)."""
    want = {_norm(n) for n in names if n}
    devs = {d.id for d in all_devices(hass) if any(_norm(n) in want for n in (d.name, d.name_by_user) if n)}
    return sorted(e.entity_id for e in er.async_get(hass).entities.values()
                  if e.domain == "update" and e.platform == "esphome" and e.device_id in devs)


def _mute_switch(hass: HomeAssistant, fw: str) -> str:
    reg = er.async_get(hass)
    e = reg.async_get(fw)
    for x in reg.entities.values() if e else []:
        if x.domain == "switch" and x.device_id == e.device_id and "mute" in x.entity_id:
            return x.entity_id
    return ""


def start(hass: HomeAssistant, names_of, auto_of):
    """Check now (after a minute) and every 10 minutes while auto_of() is on. Returns the function that stops it."""
    lock = asyncio.Lock()
    tried: dict[str, str] = {}   # entity -> the version last tried (no retry loop on a build that fails)

    async def install(fw: str, ver: str) -> None:
        call = hass.services.async_call
        mute = _mute_switch(hass, fw)
        muted = bool(mute) and (st := hass.states.get(mute)) is not None and st.state == "off"
        if muted:
            await call("switch", "turn_on", {"entity_id": mute}, blocking=True)
            await asyncio.sleep(1.5)
        _LOGGER.info("NOIR: installing %s on %s by itself", ver, fw)
        try:
            async with asyncio.timeout(INSTALL_TIMEOUT):
                await call("update", "install", {"entity_id": fw}, blocking=True)
        except Exception as err:  # noqa: BLE001 - offline, busy, download failed: the next check tries the next build
            _LOGGER.warning("NOIR: %s did not install %s: %s", fw, ver, err)
        finally:
            if muted:
                await asyncio.sleep(5)
                await call("switch", "turn_off", {"entity_id": mute}, blocking=False)

    async def check(*_) -> None:
        if not auto_of() or lock.locked():
            return
        if not APP["checked"] or APP["behind"]:   # the app first (follow.py); GitHub not reached: wait
            _LOGGER.info("NOIR auto-update: devices wait - %s", "the app updates first" if APP["behind"] else "app version not known yet")
            return
        async with lock:
            for fw in firmware_entities(hass, names_of()):
                st = hass.states.get(fw)
                if st is None or st.state == "unavailable":
                    _LOGGER.info("NOIR auto-update: %s is offline (asleep?) - next time", fw)
                    continue   # asleep / offline: next time
                try:
                    await hass.services.async_call("homeassistant", "update_entity", {"entity_id": fw}, blocking=True)
                    await asyncio.sleep(5)   # the device reads the manifest and reports
                except Exception:  # noqa: BLE001
                    pass
                st = hass.states.get(fw)
                ver = str(st.attributes.get("latest_version") or "") if st else ""
                if st and st.state == "on":
                    _LOGGER.info("NOIR auto-update: %s has %s, offers %s%s", fw, st.attributes.get("installed_version"), ver,
                                 " (tried before)" if tried.get(fw) == ver else "")
                if not st or st.state != "on" or not ver or tried.get(fw) == ver:
                    continue
                tried[fw] = ver
                await install(fw, ver)

    @callback
    def soon(*_) -> None:
        hass.async_create_task(check())

    stop_timer = async_track_time_interval(hass, check, INTERVAL)
    hass.loop.call_later(60, soon)
    return stop_timer
