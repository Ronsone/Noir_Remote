"""The app follows the remotes: a release carries the firmware and this integration with the same version (v0.7.12).
When a NOIR device runs a newer release than the app HACS has installed - however the device got it (NOIR Builder,
Settings > Updates, an automation) - this downloads that release through HACS' own update entity. HACS then asks for
a restart of Home Assistant (Settings > Repairs); we say so once with a notification. Test builds (0.7.12-beta.74)
are never followed."""
from __future__ import annotations

from datetime import timedelta
import logging
import re

from homeassistant.components import persistent_notification
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers import device_registry as dr, entity_registry as er
from homeassistant.helpers.event import async_track_time_interval

_LOGGER = logging.getLogger(__name__)
INTERVAL = timedelta(minutes=10)
REPO = re.compile(r"noir.?remote", re.I)
SEM = re.compile(r"^v?(\d+)\.(\d+)\.(\d+)$")


def _ver(v: str):
    m = SEM.match((v or "").strip())
    return tuple(int(x) for x in m.groups()) if m else None


def _norm(s: str) -> str:
    return "".join(c for c in (s or "").lower() if c.isalnum())



def all_devices(hass):
    """Every device entry. Newer Home Assistant: iterating the registry's devices gives the entries (as a mapping it is
    deprecated); older: the keys."""
    reg = dr.async_get(hass)
    for x in reg.devices:
        yield reg.devices[x] if isinstance(x, str) else x

def newest_device(hass: HomeAssistant, names: list[str]):
    """The highest release (x.y.z) a NOIR device runs, from its device info ("0.7.12 (ESPHome 2026.11.1)")."""
    want = {_norm(n) for n in names}
    best = None
    for d in all_devices(hass):
        if not any(_norm(n) in want for n in (d.name, d.name_by_user) if n):
            continue
        v = _ver(str(d.sw_version or "").split(" (")[0])
        if v and (best is None or v > best):
            best = v
    return best


def app_entity(hass: HomeAssistant) -> str:
    """HACS' update entity for this repository, or ""."""
    for e in er.async_get(hass).entities.values():
        if e.domain == "update" and e.platform == "hacs":
            st = hass.states.get(e.entity_id)
            a = st.attributes if st else {}
            if REPO.search(f"{e.entity_id} {a.get('title', '')} {a.get('friendly_name', '')} {a.get('release_url', '')}"):
                return e.entity_id
    return ""


def start(hass: HomeAssistant, names_of):
    """Check now and every 10 minutes. Returns the function that stops it."""
    done: set[tuple] = set()

    async def check(*_) -> None:
        dev = newest_device(hass, names_of())
        ent = app_entity(hass)
        st = hass.states.get(ent) if ent else None
        if dev is None or st is None or dev in done:
            return
        inst = _ver(str(st.attributes.get("installed_version", "")))
        if inst is None or dev <= inst:
            return
        target = "v%d.%d.%d" % dev
        done.add(dev)
        _LOGGER.info("NOIR: the remotes run %s, the app is %s - downloading %s", target, st.attributes.get("installed_version"), target)
        try:
            await hass.services.async_call("update", "install", {"entity_id": ent, "version": target}, blocking=True)
        except Exception as err:  # noqa: BLE001 - HACS busy or the release not known to it yet: try again next time
            done.discard(dev)
            _LOGGER.warning("NOIR: could not download %s through HACS: %s", target, err)
            return
        persistent_notification.async_create(
            hass, f"NOIR Remote {target} is downloaded, like your remotes. Restart Home Assistant to finish "
                  "(NOIR Builder > Remote > Restart Home Assistant, or Settings > System).",
            title="NOIR Remote", notification_id="noir_remote_follow")

    @callback
    def soon(event=None) -> None:
        hass.async_create_task(check())

    stop_timer = async_track_time_interval(hass, check, INTERVAL)
    stop_dev = hass.bus.async_listen(dr.EVENT_DEVICE_REGISTRY_UPDATED, soon)   # a device reports a new version
    soon()

    def stop() -> None:
        stop_timer()
        stop_dev()
    return stop
