"""NOIR Remote - Home Assistant side of the NOIR firmware.

- NOIR Builder (sidebar panel): build the screens of the remote
- GET /api/noir_remote/config?k=<key>&d=<device>&b=<board>&w=&h=&c=<caps>   configuration for one NOIR device (JSON);
  the device says who it is, so each one gets its own home screen (firmware before 0.7.6 sends only k)
- GET /api/noir_remote/states?k=<key>&e=a,b   states of lamps / TV for the remote; e=i:weather.x gives an info tile,
  e=c:calendar.x~m~0 the calendar screen (a week or month), e=m:<player>~<tab> the music screen (music.py)
  (weather, calendar, value - see info.py)
Removing the integration never deletes your screens: they stay in .storage/noir_remote until you delete that file.
"""
from __future__ import annotations

import hmac
import json
import logging
import os
import time

import voluptuous as vol
from aiohttp import web

from homeassistant.components import frontend, panel_custom, websocket_api
from homeassistant.components.http import HomeAssistantView, StaticPathConfig
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.storage import Store
from homeassistant.util import dt as dt_util

from . import info as noir_info
from . import tivibro as noir_tivibro
from . import autoupdate, follow, link, pointer
from . import vacuum as noir_vacuum
from . import images as noir_images
from . import music as noir_music
from . import dock as noir_dock
from . import voice as noir_voice
from . import firmware as noir_firmware
from . import iptv as noir_iptv
from . import smart as noir_smart
from .autoadd import maybe_add
from .const import AIRCO_IR, BOARDS, CAPS, DOMAIN, LANG_PACKS, LANGUAGES, LEGACY_DEVICE, PROFILES, STORE_VERSION, UPDATE_URLS
from .model import normalize, payload
from .tv import guess_logo, logo_list

_LOGGER = logging.getLogger(__name__)
PLATFORMS = ["climate"]


def _ir_aircos(model: dict) -> list:
    return [(u.get("name"), u.get("control")) for u in model.get("airco", {}).get("units", []) if str(u.get("control", "")).startswith("ir:")]
PANEL = "noir-builder"
STATIC = "/noir_remote_static"


class NoirData:
    def __init__(self, hass: HomeAssistant, entry: ConfigEntry) -> None:
        self.hass = hass
        self.entry = entry
        self.store = Store(hass, STORE_VERSION, DOMAIN)
        self.model: dict = {}
        self.version = ""
        self.devices: dict[str, dict] = {}   # NOIR devices seen: {name: {board, w, h, caps, seen}}
        self.zapper = noir_iptv.Zapper()     # IPTV: one zap at a time, its outcome for the remote ("z:")
        self.smart = noir_smart.Smart(hass, lambda: self.model, self._store)   # smart heating / cooling (smart.py)
        self.tivibro = noir_tivibro.TiviBro(hass)   # TiviBro's own lists, through its phone app connection (tivibro.py)

    @property
    def key(self) -> str:
        return self.entry.data.get("key", "")

    @property
    def device(self) -> str:
        return self.entry.data.get("device", "noir-remote")

    async def load(self) -> None:
        data = await self.store.async_load() or {}
        self.model = normalize(data.get("model"))
        self.version = data.get("version") or dt_util.now().isoformat(timespec="seconds")
        self.devices = {k: v for k, v in (data.get("devices") or {}).items()   # the phone panel is gone (0.11.17)
                        if isinstance(v, dict) and v.get("board") not in ("phone", "browser")}

    async def _store(self) -> None:
        await self.store.async_save({"model": self.model, "version": self.version, "devices": self.devices})

    def info(self, device: str) -> dict:
        return self.devices.get(device) or LEGACY_DEVICE

    async def seen(self, device: str, board: str, w: int, h: int, caps: list[str]) -> None:
        """A device fetched its screens and said who it is: remember it (for the Builder)."""
        new = {"board": board, "w": w, "h": h, "caps": [c for c in CAPS if c in caps]}
        old = {k: v for k, v in self.devices.get(device, {}).items() if k != "seen"}
        self.devices[device] = {**new, "seen": dt_util.now().isoformat(timespec="seconds")}
        if old != new:
            _LOGGER.info("NOIR device %s: %s %sx%s %s", device, board, w, h, ",".join(new["caps"]))
            await self._store()

    def names(self) -> list[str]:
        """All NOIR devices: the first remote, those seen, and those ESPHome offers our actions for."""
        out = [self.device] + [d for d in self.devices if d != self.device]
        for svc in self.hass.services.async_services().get("esphome", {}):
            if svc.endswith("_noir_setup"):
                dev = svc[: -len("_noir_setup")].replace("_", "-")
                if all(d.replace("-", "_") != svc[: -len("_noir_setup")] for d in out):
                    out.append(dev)
        return out

    async def tell_all(self, action: str, data: dict) -> None:
        """ESPHome action noir_<action> on every NOIR device that has it."""
        for dev in self.names():
            await self.tell(dev, action, data)

    async def tell(self, dev: str, action: str, data: dict) -> None:
        svc = f"{dev.replace('-', '_')}_noir_{action}"
        if self.hass.services.has_service("esphome", svc):
            try:
                await self.hass.services.async_call("esphome", svc, data, blocking=False)
            except Exception as err:  # noqa: BLE001
                _LOGGER.warning("Could not reach NOIR device %s (%s): %s", dev, action, err)

    async def _reload_climate(self) -> None:
        try:
            await self.hass.config_entries.async_unload_platforms(self.entry, PLATFORMS)
            await self.hass.config_entries.async_forward_entry_setups(self.entry, PLATFORMS)
        except Exception as err:  # noqa: BLE001
            _LOGGER.warning("NOIR Airco entities not reloaded: %s", err)

    def is_dock(self, device: str) -> bool:
        d = noir_dock.find(self.hass)
        return bool(d) and device.replace("-", "_") == d["slug"]

    def board(self, device: str) -> str:
        return "dock" if self.is_dock(device) else self.info(device).get("board", "")

    def update_url(self, device: str = "") -> str:
        """Where a device gets its updates: "" = the URL built into its firmware (stable). Each board has its own
        firmware, so the test channel of a board other than the Rev6 lives in its own folder (firmware/<folder>/beta)."""
        url = UPDATE_URLS.get(self.model.get("channel", "stable"), "")
        if device and self.is_dock(device):   # the dock: its own folder (firmware/dock/, link.py sends the same)
            return url.replace("/firmware/", "/firmware/dock/") if url else ""
        if device and device != self.device and device not in self.devices:
            return ""   # board not known yet (it reports it with its first config fetch): keep its own built-in URL
        board = self.info(device).get("board", "") if device else ""
        folder = BOARDS.get(board, {}).get("folder", "")
        url = url.replace("/firmware/", f"/firmware/{folder}/") if url and folder else url
        if board in noir_firmware.MIRRORED:   # through Home Assistant (firmware.py), the stable channel too
            from .config_flow import ha_host
            return noir_firmware.local(ha_host(self.hass), url or noir_firmware.builtin(board))
        return url

    async def save(self, model: dict) -> None:
        old_url = self.update_url()
        old_ac = _ir_aircos(self.model)
        self.model = normalize(model)
        if _ir_aircos(self.model) != old_ac:   # other infrared aircos: their entities again (climate.py)
            self.hass.async_create_task(self._reload_climate())
        await self.hass.async_add_executor_job(noir_iptv.prune, self.hass, self.model["tv"]["iptv"])   # logos of an older list
        if self.update_url() != old_url:   # other update channel: tell every device right away
            for dev in self.names():   # each device its own channel URL (its board's firmware)
                await self.tell(dev, "channel", {"url": self.update_url(dev)})
        self.version = dt_util.now().isoformat(timespec="seconds")
        await self._store()
        self.smart.poke()
        # every device fetches its new screens (ESPHome action noir_reload); offline ones do it within 15 min
        await self.tell_all("reload", {})

    def payload(self, device: str = "") -> dict:
        device = device or self.device
        p = payload(self.model, self.version, device, self.device, self.info(device),
                    noir_dock.block(self.hass, self.key, self.model["tv"].get("ir_via", "remote")
                                    if "ir" in self.info(device).get("caps", []) else "dock"))   # no infrared of its own: the dock
        sp = self.hass.states.get(p["audio"]["speaker"]) if p["audio"]["speaker"] else None
        if sp is not None:   # name on the Audio screen: the speaker as Home Assistant calls it
            p["audio"]["name"] = str(sp.attributes.get("friendly_name") or "")[:24]
        p["tv"]["mouse"] = "touch" in self.info(device).get("caps", []) and pointer.supported(self.hass, p["tv"]["entity"])
        return p


def _key_ok(request: web.Request, key: str) -> bool:
    return bool(key) and hmac.compare_digest(request.query.get("k", ""), key)


class ConfigView(HomeAssistantView):
    url = "/api/noir_remote/config"
    name = "api:noir_remote:config"
    requires_auth = False   # the remote has no HA token; it uses the shared key

    async def get(self, request: web.Request) -> web.Response:
        nd: NoirData | None = request.app["hass"].data.get(DOMAIN)
        if nd is None or not _key_ok(request, nd.key):
            return web.Response(status=403)
        q = request.query
        device = q.get("d", "")[:40] or nd.device
        if q.get("d"):   # firmware 0.7.6+: who is asking
            try:
                await nd.seen(device, q.get("b", "")[:20], int(q.get("w", 0)), int(q.get("h", 0)), q.get("c", "").split(","))
            except ValueError:
                pass
        if request.remote and q.get("via") != "dock":   # the key proves this device is ours: add it to ESPHome by itself
            # (not when the NOIR Dock fetched it for a remote in Eco mode - that address is the dock's)
            hass = request.app["hass"]
            hass.async_create_task(maybe_add(hass, device, request.remote, nd.entry.data.get("api_key", "")))
        return web.Response(body=json.dumps(nd.payload(device), separators=(",", ":"), ensure_ascii=False).encode(),
                            content_type="application/json", headers={"Cache-Control": "no-store"})


class ImageView(HomeAssistantView):
    """A picture (tile art, background) at the device's own pixel size, as raw RGB565 - see images.py."""
    url = "/api/noir_remote/img"
    name = "api:noir_remote:img"
    requires_auth = False   # the remote has no HA token; it uses the shared key

    async def get(self, request: web.Request) -> web.Response:
        hass = request.app["hass"]
        nd: NoirData | None = hass.data.get(DOMAIN)
        if nd is None or not _key_ok(request, nd.key):
            return web.Response(status=403)
        try:
            w, h = int(request.query.get("w", 0)), int(request.query.get("h", 0))
        except ValueError:
            return web.Response(status=400)
        pid = request.query.get("id", "")
        whole = request.query.get("fit") == "whole"   # an icon on a tile: the whole picture, not cropped
        data = (await noir_images.rgb565(hass, pid, w, h, whole) or await noir_iptv.rgb565(hass, pid, w, h)
                or await noir_music.rgb565(hass, pid, w, h))   # yours, a channel logo, or music art
        if data is None:
            return web.Response(status=404)
        return web.Response(body=data, content_type="application/octet-stream", headers={"Cache-Control": "no-store"})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/image_upload", vol.Required("data"): str})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_image_upload(hass, connection, msg):
    """A picture from the Builder (an upload or an AI result), base64 -> its id and a thumbnail."""
    try:
        pid = await noir_images.save(hass, msg["data"])
    except Exception as err:  # noqa: BLE001 - not a picture, too large
        connection.send_error(msg["id"], "bad_image", str(err))
        return
    connection.send_result(msg["id"], {"id": pid, "thumbs": await noir_images.thumbs(hass, [pid])})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/image_thumbs", vol.Required("ids"): [str]})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_image_thumbs(hass, connection, msg):
    connection.send_result(msg["id"], {"thumbs": await noir_images.thumbs(hass, msg["ids"])})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/tivibro",
                                  vol.Required("op"): vol.In(["status", "pair", "refresh", "forget", "favs"]),
                                  vol.Optional("host", default=""): str, vol.Optional("code", default=""): str})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_tivibro(hass, connection, msg):
    """NOIR Builder > TV: pair with TiviBro (the code shown on the TV), read its lists again, or forget it."""
    nd: NoirData = hass.data[DOMAIN]
    tb = nd.tivibro
    await tb.load()
    try:
        if msg["op"] == "pair":
            await tb.pair(msg["host"], msg["code"])
        elif msg["op"] == "refresh":
            await tb.refresh()
        elif msg["op"] == "forget":
            await tb.forget()
        elif msg["op"] == "favs":   # TiviBro's favourites + their logos -> the Builder's channel list 
            if not tb.paired:
                raise noir_tivibro.TiviBroError("Not paired with TiviBro")
            await tb.refresh(whole=True)
            chans = await noir_iptv.from_tivibro(hass, tb.favourites())
            connection.send_result(msg["id"], dict(tb.status(), channels=chans))
            return
    except noir_tivibro.TiviBroError as err:
        connection.send_result(msg["id"], dict(tb.status(), error=str(err)))
        return
    connection.send_result(msg["id"], tb.status())


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/iptv_logos", vol.Required("ids"): [str]})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_iptv_logos(hass, connection, msg):
    connection.send_result(msg["id"], {"logos": await noir_iptv.thumbs(hass, msg["ids"])})


class StatesView(HomeAssistantView):
    """{"entity": [state, brightness 0-255|-1, volume 0-100|-1, unit, title, artist, muted, shuffle, repeat, app, source]}"""
    url = "/api/noir_remote/states"
    name = "api:noir_remote:states"
    requires_auth = False

    async def get(self, request: web.Request) -> web.Response:
        hass = request.app["hass"]
        nd: NoirData | None = hass.data.get(DOMAIN)
        if nd is None or not _key_ok(request, nd.key):
            return web.Response(status=403)
        out = {}
        t0 = time.monotonic()
        slow = []   # (seconds, key) of the info / music / calendar keys: the remote waits 3 s for the whole answer
        asked = list(dict.fromkeys(x for x in request.query.get("e", "").split(",") if x))   # each once
        if len(asked) > 120:
            _LOGGER.warning("NOIR states: %d entities asked, only the first 120 answered", len(asked))
        for e in asked[:120]:   # lamps, info tiles, Now playing, the screen shown (was 40: a wall with many lamps lost the rest)
            if e == "z:":   # IPTV: how the last zap went (iptv.py)
                out[e] = nd.zapper.state
                continue
            if e[:2] in ("l:", "t:"):   # TiviBro's lists (tivibro.py): "l:" names, "l:<list>.<from>" a page, "t:" last play
                await nd.tivibro.load()
                if e == "t:":
                    out[e] = nd.tivibro.state
                elif e == "l:":
                    nd.tivibro.lang = nd.model.get("lang", "nl")
                    await nd.tivibro.vod_fresh()   # your saved movies and shows, at most once a minute
                    out[e] = nd.tivibro.names()
                else:
                    try:
                        g, o = (int(x) for x in e[2:].split(".", 1))
                    except ValueError:
                        continue
                    pg = await nd.tivibro.page_async(g, o)   # a show's seasons / episodes: TiviBro answers first
                    if pg is not None:
                        out[e] = pg
                continue
            if e == "k:":   # smart heating for the climate screen (smart.py row())
                r = nd.smart.row()
                if r:
                    out[e] = r
                continue
            if e[:2] in ("i:", "m:", "c:"):
                t1 = time.monotonic()
                await self._extra(hass, nd, e, out)
                slow.append((time.monotonic() - t1, e))
                continue
            st = hass.states.get(e.strip()) if e.strip() else None
            if st is None:
                continue
            a = st.attributes
            bri = a.get("brightness")
            vol_ = a.get("volume_level")
            row = [st.state, int(bri) if isinstance(bri, (int, float)) else -1,
                   round(vol_ * 100) if isinstance(vol_, (int, float)) else -1, str(a.get("unit_of_measurement") or "")]
            if st.entity_id.startswith("media_player."):
                row += [str(a.get("media_title") or "")[:80], str(a.get("media_artist") or a.get("app_name") or "")[:60],
                        bool(a.get("is_volume_muted")), bool(a.get("shuffle")), str(a.get("repeat") or ""),
                        str(a.get("app_name") or "")[:40], str(a.get("source") or "")[:40], -1.0, 0.0, 0.0,
                        noir_music.art_id(st)]   # 14: the cover (picture id) for the Now playing tile
            elif st.entity_id.startswith("climate."):   # NOIR Airco: everything the unit offers
                num = lambda x: float(x) if isinstance(x, (int, float)) else -1000.0
                row += [num(a.get("temperature")), num(a.get("current_temperature")),
                        str(a.get("fan_mode") or ""), str(a.get("swing_mode") or ""),
                        num(a.get("min_temp")), num(a.get("max_temp")),
                        "|".join(str(x) for x in (a.get("hvac_modes") or []))[:120],
                        "|".join(str(x) for x in (a.get("fan_modes") or [])[:8])[:120],
                        "|".join(str(x) for x in (a.get("swing_modes") or [])[:6])[:120],
                        str(a.get("hvac_action") or ""),   # 13: what it does now - the thermostat's flame / snow
                        num(a.get("target_temp_step")) if isinstance(a.get("target_temp_step"), (int, float)) else 0.5]
            elif st.entity_id.startswith("vacuum."):   # NOIR Vacuum: battery, fan speed and its choices
                row += [noir_vacuum.battery(hass, st), str(a.get("fan_speed") or ""),
                        "|".join(str(x) for x in (a.get("fan_speed_list") or [])[:10])[:160]]
            elif st.entity_id.startswith("select."):   # e.g. a vacuum's cleaning mode, suction, mop water
                row += ["|".join(str(x) for x in (a.get("options") or [])[:12])[:200]]
            out[st.entity_id] = row
        out["_v"] = nd.version   # the configuration's version: a remote on ESP-NOW (no Home Assistant link) fetches it when it changed
        if (took := time.monotonic() - t0) > 1.5:
            _LOGGER.warning("NOIR states took %.1f s (the remote waits 3 s) - slowest: %s", took,
                            ", ".join(f"{k} {d:.1f} s" for d, k in sorted(slow, reverse=True)[:3]))
        return web.Response(body=json.dumps(out, separators=(",", ":"), ensure_ascii=False).encode(),
                            content_type="application/json", headers={"Cache-Control": "no-store"})

    @staticmethod
    async def _extra(hass, nd, e: str, out: dict) -> None:
        """An info tile (i:), the music screen (m:) or the calendar screen (c:): a ready-made object."""
        lang = nd.model.get("lang", "nl")
        if e.startswith("i:"):
            if (obj := await noir_info.info(hass, e[2:].strip(), lang)):
                out[e] = obj
        elif e.startswith("m:"):
            out[e] = await noir_music.view(hass, e[2:].strip())
        elif (obj := await noir_info.cal_view(hass, e[2:].strip(), lang)):
            out[e] = obj


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/get"})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_get(hass, connection, msg):
    nd: NoirData = hass.data[DOMAIN]
    profiles = [{"key": k, "name": v["name"], "tested": v.get("tested", "")} for k, v in PROFILES.items()]
    devices = [{"name": d, "primary": d == nd.device, **nd.info(d)} for d in nd.names()]
    connection.send_result(msg["id"], {"model": nd.model, "version": nd.version, "device": nd.device, "devices": devices,
                                       "dock": bool(noir_dock.find(hass)), "dock_name": noir_dock.find(hass).get("slug", ""),
                                       "boards": {k: {"name": v["name"]} for k, v in BOARDS.items()},
                                       "profiles": profiles, "logos": logo_list(),
                                       "airco_ir": [{"key": k, "name": v} for k, v in AIRCO_IR.items()],
                                       "languages": [{"code": k, "name": v} for k, v in LANGUAGES.items()],
                                       "packs": LANG_PACKS})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/logo", vol.Required("names"): [str]})
@websocket_api.require_admin
@websocket_api.callback
def ws_logo(hass, connection, msg):
    """Best logo for each source name (NOIR Builder fills new sources with it)."""
    connection.send_result(msg["id"], {"logos": [guess_logo(n) for n in msg["names"][:40]]})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/test", vol.Required("profile"): str,
                                  vol.Required("key"): str, vol.Optional("device"): str})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_test(hass, connection, msg):
    """NOIR Builder "Test": the remote sends one infrared code of a profile (e.g. power_on)."""
    nd: NoirData = hass.data[DOMAIN]
    p = PROFILES.get(msg["profile"])
    code = (p or {}).get("codes", {}).get(msg["key"])
    svc = f"{msg.get('device', nd.device).replace('-', '_')}_noir_ir"
    if p is None or code is None:
        connection.send_error(msg["id"], "unknown", "Unknown profile or key")
    elif not hass.services.has_service("esphome", svc):
        connection.send_error(msg["id"], "no_remote", "Remote not found in ESPHome")
    else:
        await hass.services.async_call("esphome", svc, {"protocol": p["protocol"], "address": int(p["address"]),
                                                        "command": int(code)}, blocking=True)
        connection.send_result(msg["id"], {"sent": True})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/firmwares", vol.Optional("device"): str})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_firmwares(hass, connection, msg):
    """NOIR Builder > Updates: the last 5 firmware builds for this device's board (firmware.py)."""
    nd: NoirData = hass.data[DOMAIN]
    board = nd.board(msg.get("device") or nd.device)
    connection.send_result(msg["id"], {"list": await noir_firmware.history(hass, board)})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/app_versions"})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_app_versions(hass, connection, msg):
    """NOIR Builder > Updates: the last 5 releases of NOIR Remote itself (HACS installs the chosen one)."""
    connection.send_result(msg["id"], {"list": await noir_firmware.app_releases(hass)})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/firmware_source", vol.Optional("device"): str,
                                  vol.Required("version"): str})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_firmware_source(hass, connection, msg):
    """Point the device's update at one build of the list ("" = its normal channel again); the Builder then
    installs it through the device's update entity."""
    nd: NoirData = hass.data[DOMAIN]
    dev = msg.get("device") or nd.device
    board = nd.board(dev)
    ver = msg["version"].strip()
    if ver and ver not in [x["v"] for x in await noir_firmware.history(hass, board)]:
        connection.send_error(msg["id"], "unknown", "Unknown firmware version")
        return
    url = noir_firmware.manifest(board, ver) if ver else nd.update_url(dev)
    if ver and board in noir_firmware.MIRRORED:
        from .config_flow import ha_host
        url = noir_firmware.local(ha_host(hass), url)
    await nd.tell(dev, "channel", {"url": url})
    connection.send_result(msg["id"], {"ok": True})


@websocket_api.websocket_command({vol.Required("type"): "noir_remote/save", vol.Required("model"): dict})
@websocket_api.require_admin
@websocket_api.async_response
async def ws_save(hass, connection, msg):
    nd: NoirData = hass.data[DOMAIN]
    await nd.save(msg["model"])
    connection.send_result(msg["id"], {"version": nd.version})


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    nd = NoirData(hass, entry)
    await nd.load()
    first = DOMAIN not in hass.data
    hass.data[DOMAIN] = nd

    async def set_mode(call) -> None:   # the remote's own settings screen: Full / Eco
        cur: NoirData = hass.data[DOMAIN]
        await cur.save({**cur.model, "mode": "eco" if call.data.get("mode") == "eco" else "full"})

    hass.services.async_register(DOMAIN, "set_mode", set_mode, schema=vol.Schema({vol.Required("mode"): vol.In(["full", "eco"])}))

    async def set_ir_via(call) -> None:   # the remote's settings screen: who sends the TV's infrared
        cur: NoirData = hass.data[DOMAIN]
        tv = {**cur.model.get("tv", {}), "ir_via": "dock" if call.data.get("via") == "dock" else "remote"}
        await cur.save({**cur.model, "tv": tv})

    async def smart(call) -> None:   # the climate screen: Slim / Verwarmen / Koelen, or today's temperature
        cur: NoirData = hass.data[DOMAIN]
        mode = call.data.get("mode")
        if mode in ("smart", "heat", "cool", "away") and cur.model.get("smart", {}).get("cv"):
            sm = cur.model["smart"]
            if mode == "away":   # Weg: on / off (no date: until you switch it off)
                on = not (sm.get("away") or sm.get("away_until", "") > dt_util.now().strftime("%Y-%m-%d"))
                cur.model["smart"] = {**sm, "on": True, "away": on, "away_until": "" if not on else sm.get("away_until", "")}
            else:
                cur.model["smart"] = {**sm, "mode": mode, "on": True, "away": False, "away_until": ""}
            await cur._store()   # no reload of the screens: the mode comes along with the states
        t = call.data.get("target")
        cur.smart.set(target=float(t) if t not in (None, "") else None)

    hass.services.async_register(DOMAIN, "smart", smart, schema=vol.Schema({
        vol.Optional("mode"): vol.In(["smart", "heat", "cool", "away"]), vol.Optional("target"): vol.Any(None, vol.Coerce(float), "")}))

    hass.services.async_register(DOMAIN, "set_ir_via", set_ir_via, schema=vol.Schema({vol.Required("via"): vol.In(["remote", "dock"])}))

    async def mouse(call) -> None:   # the remote's touchpad screen -> the TV's cursor (pointer.py)
        cur: NoirData = hass.data[DOMAIN]
        d = call.data
        await pointer.send(hass, d.get("entity_id") or cur.model.get("tv", {}).get("entity", ""),
                           d.get("dx", 0), d.get("dy", 0), d.get("scroll", 0), bool(d.get("click", 0)))

    hass.services.async_register(DOMAIN, "pointer", mouse, schema=vol.Schema({
        vol.Optional("dx", default=0): vol.Coerce(int), vol.Optional("dy", default=0): vol.Coerce(int),
        vol.Optional("scroll", default=0): vol.Coerce(int), vol.Optional("click", default=0): vol.Coerce(int),
        vol.Optional("entity_id"): str}))
    async def keyboard(call) -> None:   # the remote's keyboard screen -> the TV's on-screen keyboard (pointer.py)
        cur: NoirData = hass.data[DOMAIN]
        d = call.data
        await pointer.text(hass, d.get("entity_id") or cur.model.get("tv", {}).get("entity", ""),
                           d.get("text", ""), bool(d.get("enter", 0)), d.get("delete", 0))

    hass.services.async_register(DOMAIN, "text", keyboard, schema=vol.Schema({
        vol.Optional("text", default=""): str, vol.Optional("enter", default=0): vol.Coerce(int),
        vol.Optional("delete", default=0): vol.Coerce(int), vol.Optional("entity_id"): str}))
    async def vacuum_room(call) -> None:   # the remote's room tile -> the brand's own room cleaning (vacuum.py)
        cur: NoirData = hass.data[DOMAIN]
        await noir_vacuum.clean_room(hass, call.data.get("entity_id") or cur.model.get("vacuum", {}).get("entity", ""),
                                     call.data["segment"])

    async def music_play(call) -> None:   # a song of a playlist / album on the music screen: play from there (music.py)
        await noir_music.play(hass, call.data["entity_id"], call.data["uri"], call.data.get("index", 0))

    hass.services.async_register(DOMAIN, "music_play", music_play, schema=vol.Schema({
        vol.Required("entity_id"): str, vol.Required("uri"): str,
        vol.Optional("index", default=0): vol.Coerce(int)}))

    async def iptv_zap(call) -> None:   # the remote's channel list: only the stream id comes in (iptv.py)
        cur: NoirData = hass.data[DOMAIN]
        hass.async_create_task(cur.zapper.zap(hass, cur.model, call.data["stream_id"]))   # may wait for the TV

    hass.services.async_register(DOMAIN, "iptv_zap", iptv_zap, schema=vol.Schema({
        vol.Required("stream_id"): vol.All(vol.Coerce(int), vol.Range(min=1, max=10 ** 9 - 1))}))

    async def tivibro_play(call) -> None:   # a channel of one of TiviBro's lists: positions only (tivibro.py checks them)
        cur: NoirData = hass.data[DOMAIN]
        await cur.tivibro.load()
        hass.async_create_task(cur.tivibro.play(call.data["rev"], call.data["list"], call.data["index"]))

    hass.services.async_register(DOMAIN, "tivibro_play", tivibro_play, schema=vol.Schema({
        vol.Required("rev"): vol.Coerce(int), vol.Required("list"): vol.All(vol.Coerce(int), vol.Range(min=0, max=2_000_000_000)),
        vol.Required("index"): vol.All(vol.Coerce(int), vol.Range(min=0, max=99999))}))

    async def screens_off(call) -> None:   # All off on a NOIR device: the wall panels' screens go off until touched
        await hass.data[DOMAIN].tell_all("screen", {"lit": False})

    hass.services.async_register(DOMAIN, "screens_off", screens_off)
    hass.services.async_register(DOMAIN, "vacuum_room", vacuum_room, schema=vol.Schema({
        vol.Required("segment"): vol.Coerce(int), vol.Optional("entity_id"): str}))
    if first:   # views and paths can't be unregistered - only once per HA start
        hass.http.register_view(ConfigView())
        hass.http.register_view(StatesView())
        hass.http.register_view(ImageView())
        hass.http.register_view(noir_firmware.MirrorView())
        websocket_api.async_register_command(hass, ws_iptv_logos)
        websocket_api.async_register_command(hass, ws_tivibro)
        websocket_api.async_register_command(hass, ws_image_upload)
        websocket_api.async_register_command(hass, ws_image_thumbs)
        websocket_api.async_register_command(hass, ws_get)
        websocket_api.async_register_command(hass, ws_save)
        websocket_api.async_register_command(hass, ws_logo)
        websocket_api.async_register_command(hass, ws_test)
        websocket_api.async_register_command(hass, ws_firmwares)
        websocket_api.async_register_command(hass, ws_firmware_source)
        websocket_api.async_register_command(hass, ws_app_versions)
        await hass.http.async_register_static_paths(
            [StaticPathConfig(STATIC, os.path.join(os.path.dirname(__file__), "frontend"), cache_headers=False)])
    from .config_flow import ha_host
    auto = lambda: hass.data[DOMAIN].model.get("auto_update") is True   # noqa: E731
    entry.async_on_unload(follow.start(hass, lambda: hass.data[DOMAIN].names(), auto,
                                       lambda: hass.data[DOMAIN].model.get("channel", "stable")))   # the app follows the remotes' release
    entry.async_on_unload(autoupdate.start(hass, lambda: hass.data[DOMAIN].names() + [noir_dock.find(hass).get("slug", "")], auto))   # devices install new builds
    entry.async_on_unload(link.start(hass, nd.device, ha_host, nd.key, lambda dev: hass.data[DOMAIN].update_url(dev)))   # the remote links itself
    entry.async_on_unload(noir_voice.start(hass))   # "speel <artist / playlist / album / song>" through Music Assistant
    entry.async_on_unload(nd.smart.start())   # smart heating / cooling: airco or central heating, the cheapest
    if PANEL not in hass.data.get("frontend_panels", {}):
        # cache-buster follows the file itself, so a new Builder always loads after an update
        js = os.path.join(os.path.dirname(__file__), "frontend", "noir-builder.js")
        stamp = int(await hass.async_add_executor_job(os.path.getmtime, js))
        await panel_custom.async_register_panel(
            hass, webcomponent_name="noir-builder", frontend_url_path=PANEL,
            module_url=f"{STATIC}/noir-builder.js?v={stamp}", sidebar_title="NOIR Builder",
            sidebar_icon="mdi:view-grid-outline", require_admin=True)
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)   # climate.py: aircos through the dock
    return True


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    await hass.config_entries.async_unload_platforms(entry, PLATFORMS)
    frontend.async_remove_panel(hass, PANEL)
    frontend.async_remove_panel(hass, "noir", warn_if_unknown=False)   # the phone panel of older versions
    return True
