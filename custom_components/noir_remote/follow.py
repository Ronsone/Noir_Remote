"""The app follows the remotes: a release carries the firmware and this integration with the same version (v0.7.12).
When a NOIR device runs a newer release than the app HACS has installed - however the device got it (NOIR Builder,
Settings > Updates, an automation) - this downloads that release through HACS' own update entity. HACS then asks for
a restart of Home Assistant (Settings > Repairs); we say so once with a notification. Test builds (0.7.12-beta.74)
are followed only with automatic updates on (NOIR Builder > Updates).

Automatic updates on: the app goes FIRST - the newest release of the chosen channel (test or stable) straight from
GitHub, then Home Assistant restarts by itself; the devices wait for that (autoupdate.py reads APP)."""
from __future__ import annotations

import asyncio
from datetime import timedelta
import logging
import re

from homeassistant.components import persistent_notification
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers import device_registry as dr, entity_registry as er
from homeassistant.helpers.event import async_track_time_interval

_LOGGER = logging.getLogger(__name__)
INTERVAL = timedelta(minutes=10)
APP = {"checked": False, "behind": False}   # automatic updates: the devices wait until the app is current
REPO = re.compile(r"noir.?remote", re.I)
SEM = re.compile(r"^v?(\d+)\.(\d+)\.(\d+)(?:-beta\.(\d+))?$")


def _ver(v: str, beta: bool = False):
    """(x, y, z, 1, 0) for a release, (x, y, z, 0, n) for test build n (older than the release x.y.z); None else."""
    m = SEM.match((v or "").strip())
    if not m or (m.group(4) and not beta):
        return None
    x, y, z, b = m.groups()
    return (int(x), int(y), int(z), 0 if b else 1, int(b or 0))


def _tag(v: tuple) -> str:
    return "v%d.%d.%d" % v[:3] + ("" if v[3] else "-beta.%d" % v[4])


def _norm(s: str) -> str:
    return "".join(c for c in (s or "").lower() if c.isalnum())



def all_devices(hass):
    """Every device entry. Newer Home Assistant: iterating the registry's devices gives the entries (as a mapping it is
    deprecated); older: the keys."""
    reg = dr.async_get(hass)
    for x in reg.devices:
        yield reg.devices[x] if isinstance(x, str) else x

def newest_device(hass: HomeAssistant, names: list[str], beta: bool = False):
    """The highest release (x.y.z; with beta also test builds) a NOIR device runs, from its device info
    ("0.7.12 (ESPHome 2026.11.1)")."""
    want = {_norm(n) for n in names}
    best = None
    for d in all_devices(hass):
        if not any(_norm(n) in want for n in (d.name, d.name_by_user) if n):
            continue
        v = _ver(str(d.sw_version or "").split(" (")[0], beta)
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


async def _newest_release(hass: HomeAssistant, channel: str):
    from .firmware import app_releases   # GitHub's release list (cached 5 minutes)
    best = None
    for r in await app_releases(hass):
        if channel != "test" and r.get("ch") != "stable":
            continue
        v = _ver(r.get("v", ""), beta=True)
        if v and (best is None or v > best):
            best = v
    return best


def start(hass: HomeAssistant, names_of, auto_of=lambda: False, channel_of=lambda: "stable"):
    """Check now and every 10 minutes. Returns the function that stops it."""
    done: set[tuple] = set()

    async def check(*_) -> None:
        auto = auto_of()
        if auto:   # the app first: the newest release of the channel
            ent = app_entity(hass)
            st = hass.states.get(ent) if ent else None
            inst = _ver(str(st.attributes.get("installed_version", "")), beta=True) if st else None
            rel = await _newest_release(hass, channel_of())
            APP["behind"] = bool(inst and rel and rel > inst)
            APP["checked"] = bool(inst and rel)
            if not APP["checked"]:
                _LOGGER.info("NOIR auto-update: app %s, newest %s release %s (HACS entity %s)",
                             st.attributes.get("installed_version") if st else "?", channel_of(), rel, ent or "not found")
            if not APP["behind"]:
                return
            dev = rel
        else:
            APP["checked"], APP["behind"] = False, False
            dev = newest_device(hass, names_of())
        ent = app_entity(hass)
        st = hass.states.get(ent) if ent else None
        if dev is None or st is None or dev in done:
            return
        inst = _ver(str(st.attributes.get("installed_version", "")), beta=True)
        if inst is None or dev <= inst:
            return
        target = _tag(dev)
        done.add(dev)
        _LOGGER.info("NOIR: %s is out, the app is %s - downloading it", target, st.attributes.get("installed_version"))
        try:
            await hass.services.async_call("update", "install", {"entity_id": ent, "version": target}, blocking=True)
        except Exception as err:  # noqa: BLE001 - HACS busy or the release not known to it yet: try again next time
            done.discard(dev)
            _LOGGER.warning("NOIR: could not download %s through HACS: %s", target, err)
            return
        got = None
        for _ in range(12):   # HACS updates its entity a moment after the download
            now = hass.states.get(ent)
            got = _ver(str(now.attributes.get("installed_version", "")), beta=True) if now else None
            if got == dev or not auto:
                break
            await asyncio.sleep(5)
        if auto and got == dev:   # downloaded for sure (never a restart loop on a failed download)
            _LOGGER.warning("NOIR: %s downloaded - restarting Home Assistant by itself (automatic updates)", target)
            await asyncio.sleep(10)
            await hass.services.async_call("homeassistant", "restart", {}, blocking=False)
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
