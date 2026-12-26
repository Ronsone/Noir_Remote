"""Link the remote to Home Assistant by itself - no keys, no files.

Since firmware 0.3 a NOIR device holds no secrets. Every 20 seconds this module does, for every NOIR device (the first
remote and each one with the action noir_setup, e.g. a wall panel):
1. confirms ESPHome's "New device found" for the remote (Home Assistant then gives it an encryption key itself);
2. lets the remote run Home Assistant actions (ESPHome switches that off for new devices);
3. tells the remote where Home Assistant is and the shared key (action noir_setup);
4. tells the remote where its updates come from (action noir_channel: stable or test).
3 and 4 go once per Home Assistant start, and again every time the remote comes back online (after a reset, a flash
via USB or empty batteries it may have lost them). Sending the same again changes nothing on the remote.
"""
from __future__ import annotations

from datetime import timedelta
import logging

from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers import device_registry as dr, entity_registry as er
from homeassistant.helpers.event import async_track_time_interval

from . import dock as noir_dock
from .autoadd import ESPHOME, allow_actions
from .follow import all_devices

_LOGGER = logging.getLogger(__name__)
INTERVAL = timedelta(seconds=20)
REFRESH_ROUNDS = 15   # x INTERVAL = 5 minutes (the device fetches its screens again only when host or key changed)


def _norm(s: str) -> str:
    return "".join(c for c in (s or "").lower() if c.isalnum())


def _devices(hass: HomeAssistant, primary: str) -> list[str]:
    """Every NOIR device: the first remote plus each one whose ESPHome actions include noir_setup (noir-wall, ...)."""
    out = [primary]
    for svc in hass.services.async_services().get(ESPHOME, {}):
        if svc.endswith("_noir_setup"):
            slug = svc[: -len("_noir_setup")]
            if all(d.replace("-", "_") != slug for d in out):
                out.append(slug.replace("_", "-"))
    return out


def start(hass: HomeAssistant, device: str, host_of, key: str, update_url=lambda dev: ""):
    """Start the link loop for every NOIR device. Returns the function that stops it."""
    sent: set[str] = set()
    busy: set[str] = set()
    was_online: dict[str, bool] = {}
    sent_url: dict[str, str] = {}   # update channel URL last sent to the dock
    rounds = [0]

    def online(dev: str) -> bool:
        """True while ESPHome has this device connected (one of its entities is not unavailable)."""
        devs, ents = dr.async_get(hass), er.async_get(hass)
        for d in all_devices(hass):
            if not any(_norm(n) == _norm(dev) for n in (d.name, d.name_by_user) if n):
                continue
            for e in er.async_entries_for_device(ents, d.id):
                if e.platform == ESPHOME and (st := hass.states.get(e.entity_id)) and st.state != "unavailable":
                    return True
        return False

    async def confirm(flow_id: str) -> None:
        try:
            result = await hass.config_entries.flow.async_configure(flow_id, {})
            if result.get("type") == "create_entry":
                _LOGGER.info("NOIR device added to ESPHome")
        except Exception as err:  # noqa: BLE001 - the person can still confirm it by hand
            _LOGGER.debug("Could not confirm the ESPHome flow for the device: %s", err)
        finally:
            busy.discard(flow_id)

    async def setup_device(svc: str) -> None:
        host = host_of(hass)   # asked late: early in the start Home Assistant may not know its own address yet
        if "x" in host:
            return
        try:
            await hass.services.async_call(ESPHOME, svc, {"host": host, "key": key}, blocking=True)
            sent.add(svc)
            _LOGGER.info("NOIR device set up via %s (Home Assistant at %s)", svc, host)
        except Exception as err:  # noqa: BLE001 - try again next round
            _LOGGER.debug("%s not sent yet: %s", svc, err)

    async def send_channel(svc: str, url: str) -> None:
        try:
            await hass.services.async_call(ESPHOME, svc, {"url": url}, blocking=True)
        except Exception as err:  # noqa: BLE001 - asleep or offline: it goes again when the device is back
            _LOGGER.debug("%s not sent yet: %s", svc, err)

    @callback
    def tick(_now=None) -> None:
        # 1. "New device found: noir-..." -> confirm it (the first remote, or any device called noir-something)
        for flow in hass.config_entries.flow.async_progress_by_handler(ESPHOME):
            name = (flow.get("context", {}).get("title_placeholders") or {}).get("name", "")
            ours = _norm(device) in _norm(name) or _norm(name).startswith("noir")
            if flow.get("step_id") == "discovery_confirm" and ours and flow["flow_id"] not in busy:
                busy.add(flow["flow_id"])
                hass.async_create_task(confirm(flow["flow_id"]))
        rounds[0] += 1
        # every few minutes host and key go again anyway: a restart quicker than one round is not seen as "offline"
        # (the wall panel was back in 11 s and stayed "not set up"). Not the channel: a build picked in the Builder
        # points it at that build until the device restarts.
        refresh = rounds[0] % REFRESH_ROUNDS == 0
        for dev in _devices(hass, device):
            slug = dev.replace("-", "_")
            if refresh:
                sent.discard(f"{slug}_noir_setup")
            # back online (reset, flash, batteries)? then host, key and channel go again
            now_online = online(dev)
            if now_online and not was_online.get(dev, False):
                sent.difference_update({f"{slug}_noir_setup", f"{slug}_noir_channel"})
            was_online[dev] = now_online
            # 2. actions allowed (once per start, so you can still switch it off yourself)
            if f"allowed:{dev}" not in sent and allow_actions(hass, None, dev):
                sent.add(f"allowed:{dev}")
            # 3. host + key to the device (firmware 0.3+ has the action)
            svc = f"{slug}_noir_setup"
            if svc not in sent and hass.services.has_service(ESPHOME, svc):
                hass.async_create_task(setup_device(svc))
            # 4. update channel (firmware 0.7+ has the action)
            chan = f"{slug}_noir_channel"
            if chan not in sent and hass.services.has_service(ESPHOME, chan):
                sent.add(chan)
                hass.async_create_task(send_channel(chan, update_url(dev)))

        # 5. the NOIR Dock: the token it accepts ESP-NOW packets with (dock.py)
        d = noir_dock.find(hass)
        if d:
            dev = d["slug"].replace("_", "-")
            svc = f"{d['slug']}_noir_token"
            now_online = online(dev)
            if now_online and not was_online.get(dev, False):
                sent.discard(svc)
                sent_url.pop(f"{d['slug']}_noir_channel", None)
            was_online[dev] = now_online
            if f"allowed:{dev}" not in sent and allow_actions(hass, None, dev):   # 433 MHz learning sends events
                sent.add(f"allowed:{dev}")
            if svc not in sent and hass.services.has_service(ESPHOME, svc):
                sent.add(svc)
                hass.async_create_task(send_token(svc))
            # its update channel too (test builds of the dock live in firmware/dock/beta)
            base = update_url("")
            url = base.replace("/firmware/", "/firmware/dock/") if base else ""
            chan = f"{d['slug']}_noir_channel"
            if now_online and sent_url.get(chan) != url and hass.services.has_service(ESPHOME, chan):
                sent_url[chan] = url
                hass.async_create_task(send_channel(chan, url))

    async def send_token(svc: str) -> None:
        try:
            await hass.services.async_call(ESPHOME, svc, {"token": noir_dock.token(key)}, blocking=True)
            _LOGGER.info("NOIR Dock: token sent (%s)", svc)
        except Exception as err:  # noqa: BLE001 - offline: it goes again when the dock is back
            sent.discard(svc)
            _LOGGER.debug("%s not sent yet: %s", svc, err)

    tick()
    return async_track_time_interval(hass, tick, INTERVAL)
