"""IPTV channel list: your channels on the remote, one tap = the TV jumps there (TiviBro on LG webOS).

The list is your TiviBro favourites (NOIR Builder > Favourites from TiviBro, tivibro.py): Home Assistant fetches their
logos, keeps the channels in the Builder model (.storage/noir_remote, local in Home Assistant - never in the
repository) and the logos in <config>/noir_remote/iptv/<id>.png (id = a short hash, one file per picture, even when
several channels share it). The remote gets [number, name, logo id] with its configuration and asks a logo at its
own pixel size (GET /api/noir_remote/img?id=<logo id>, raw RGB565) only when that row comes into view.

Zapping: the remote sends only the number (action noir_remote.iptv_zap). Home Assistant accepts only numbers from the
saved list, builds the command itself and sends it through the LG integration, with TiviBro's own channel key:
  ssap://system.launcher/launch {"id": "app.tivibro.tv", "params": {"open": {"action": "channel", "key": "<key>"}}}
(proven on an LG OLED65B56LA, TiviBro 0.5.10382, with TiviBro open). The remote switches a TV that is off on first
(its own infrared or Home Assistant); this waits until the TV is connected. The outcome goes back in the states
answer ("z:"), so the remote can show a short message when it failed.
"""
from __future__ import annotations

import asyncio
import base64
import hashlib
import io
import logging
from pathlib import Path
import re
import time

import aiohttp
from PIL import Image

from homeassistant.core import HomeAssistant

from . import images as noir_images
from . import pointer

_LOGGER = logging.getLogger(__name__)

APP = "app.tivibro.tv"
MAX_CHANNELS = 300                  # on the remote: ~15 kB of its configuration
LOGO_SIDE = 96                      # what we keep of a logo (the remote draws 34 px, the wall a little more)
ID = re.compile(r"^[0-9a-f]{12}$")
WAIT_ON = 30                        # s: a TV that is switching on gets this long to connect


def folder(hass: HomeAssistant) -> Path:
    return Path(hass.config.path("noir_remote", "iptv"))


def _logo(raw: bytes, formats: tuple) -> bytes:
    """A real picture -> square PNG, at most LOGO_SIDE, see-through parts on black (the colour behind the logo on the remote)."""
    img = Image.open(io.BytesIO(raw))
    if img.format not in formats:
        raise ValueError(f"not a {'/'.join(formats)}")
    if img.width > 4096 or img.height > 4096:
        raise ValueError("too large")
    img = img.convert("RGBA")
    img.thumbnail((LOGO_SIDE, LOGO_SIDE), Image.Resampling.LANCZOS)
    side = max(img.width, img.height)
    bg = Image.new("RGB", (side, side), (0, 0, 0))
    bg.paste(img, ((side - img.width) // 2, (side - img.height) // 2), mask=img.getchannel("A"))
    out = io.BytesIO()
    bg.save(out, "PNG", optimize=True)
    return out.getvalue()


def clean(v) -> dict:
    """The Builder model's tv.iptv: {"source": TV source that shows the list, "channels": [...]} (your order)."""
    v = v if isinstance(v, dict) else {}
    chans, seen = [], set()
    for c in v.get("channels") or []:
        if not isinstance(c, dict):
            continue
        try:
            sid = int(c.get("sid"))
        except (TypeError, ValueError):
            continue
        name = str(c.get("name") or "").strip()[:40]
        if sid <= 0 or sid in seen or not name:
            continue
        seen.add(sid)
        ch = {"sid": sid, "name": name, "cat": str(c.get("cat") or "")[:30], "fav": bool(c.get("fav")),
              "logo": str(c.get("logo") or "") if ID.match(str(c.get("logo") or "")) else ""}
        if isinstance(c.get("num"), int):
            ch["num"] = c["num"]
        k = c.get("k")
        if isinstance(k, str) and 0 < len(k) <= 200 and k.isprintable():   # a TiviBro favourite: its own channel key
            ch["k"] = k
        chans.append(ch)
    return {"source": str(v.get("source") or "")[:40], "channels": chans[:MAX_CHANNELS]}


WEB_LOGO = 2 * 1024 * 1024          # one logo from the provider's server


def _store_logo(hass: HomeAssistant, raw: bytes) -> str:
    png = _logo(raw, ("PNG", "JPEG", "WEBP", "GIF", "BMP", "ICO"))
    lid = hashlib.sha1(png).hexdigest()[:12]
    d = folder(hass)
    d.mkdir(parents=True, exist_ok=True)
    (d / f"{lid}.png").write_bytes(png)
    return lid


async def _web_logo(hass: HomeAssistant, session, url: str) -> str:
    """A favourite's logo from the address TiviBro uses -> logo id ("" when it cannot be had: the name stays)."""
    try:
        if url.startswith("data:image/"):
            raw = base64.b64decode(url.split(",", 1)[1], validate=False)
        else:
            async with session.get(url, timeout=aiohttp.ClientTimeout(total=15), allow_redirects=True) as r:
                if r.status != 200:
                    raise ValueError(f"HTTP {r.status}")
                raw = await r.content.read(WEB_LOGO + 1)   # a stream: read on until the end, at most WEB_LOGO
                while len(raw) <= WEB_LOGO:
                    more = await r.content.read(WEB_LOGO + 1 - len(raw))
                    if not more:
                        break
                    raw += more
                if len(raw) > WEB_LOGO:
                    raise ValueError("too large")
        return await hass.async_add_executor_job(_store_logo, hass, raw)
    except Exception as err:  # noqa: BLE001 - a logo that does not come: the channel keeps its name
        _LOGGER.info("NOIR IPTV: logo %s not used: %s", url[:80], err)
        return ""


async def from_tivibro(hass: HomeAssistant, favs: list[dict]) -> list[dict]:
    """TiviBro's favourites as NOIR's channel list, with their logos (stored here)."""
    from homeassistant.helpers.aiohttp_client import async_get_clientsession
    session = async_get_clientsession(hass)
    favs = favs[:MAX_CHANNELS]
    sem = asyncio.Semaphore(6)
    cache: dict[str, asyncio.Task] = {}

    async def one(url: str) -> str:
        async with sem:
            return await _web_logo(hass, session, url)

    for f in favs:
        u = f.get("logo_url") or ""
        if u and u not in cache:
            cache[u] = asyncio.ensure_future(one(u))
    logos = dict(zip(cache, await asyncio.gather(*cache.values()))) if cache else {}
    out, used = [], set()
    for f in favs:
        sid = int(hashlib.sha1(f["k"].encode()).hexdigest()[:7], 16) + 1   # stable number for the remote
        while sid in used:
            sid += 1
        used.add(sid)
        ch = {"sid": sid, "name": f["name"][:40] or "?", "cat": "TiviBro", "fav": True,
              "logo": logos.get(f.get("logo_url") or "", ""), "k": f["k"]}
        if str(f.get("num") or "").isdigit():
            ch["num"] = int(f["num"])
        out.append(ch)
    return out


def block(v: dict) -> dict:
    """For the remote: {"src": source, "ch": [[stream_id, name, logo id], ...]} or {} (no list)."""
    if not v.get("source") or not v.get("channels"):
        return {}
    return {"src": v["source"], "ch": [[c["sid"], c["name"], c["logo"]] for c in v["channels"]]}


def prune(hass: HomeAssistant, v: dict) -> None:
    """Logos no channel uses any more (an older upload): gone."""
    keep = {c["logo"] for c in v.get("channels", []) if c.get("logo")}
    d = folder(hass)
    if not d.exists():
        return
    for p in d.glob("*.png"):
        if p.stem not in keep:
            p.unlink(missing_ok=True)


def _open(hass: HomeAssistant, lid: str) -> Image.Image | None:
    if not ID.match(lid or ""):
        return None
    p = folder(hass) / f"{lid}.png"
    return Image.open(p).convert("RGB") if p.exists() else None


_cache: dict[tuple, bytes] = {}


def _rgb565(hass: HomeAssistant, lid: str, w: int, h: int) -> bytes | None:
    key = (lid, w, h)
    if key not in _cache:
        img = _open(hass, lid)
        if img is None:
            return None
        if len(_cache) > 400:
            _cache.clear()
        _cache[key] = noir_images.to_rgb565(img, w, h)
    return _cache[key]


async def rgb565(hass: HomeAssistant, lid: str, w: int, h: int) -> bytes | None:
    if not (8 <= w <= 512 and 8 <= h <= 512):
        return None
    return await hass.async_add_executor_job(_rgb565, hass, lid, w, h)


def _thumb(hass: HomeAssistant, lid: str) -> str:
    import base64
    p = folder(hass) / f"{lid}.png" if ID.match(lid or "") else None
    return "data:image/png;base64," + base64.b64encode(p.read_bytes()).decode() if p and p.exists() else ""


async def thumbs(hass: HomeAssistant, ids: list[str]) -> dict[str, str]:
    """The Builder: the logos as small PNGs (they are 96 px already)."""
    out = {}
    for lid in dict.fromkeys(ids[:MAX_CHANNELS]):
        if (t := await hass.async_add_executor_job(_thumb, hass, lid)):
            out[lid] = t
    return out


class Zapper:
    """One zap at a time; a newer tap wins. state = what the remote reads back ("z:" in the states answer)."""

    def __init__(self) -> None:
        self.seq = 0
        self.state = {"n": 0, "ok": 1, "sid": 0, "last": 0, "msg": ""}

    def _done(self, sid: int, ok: bool, msg: str = "") -> None:
        self.state = {"n": self.state["n"] + 1, "ok": int(ok), "sid": sid,
                      "last": sid if ok else self.state["last"], "msg": msg[:40], "t": int(time.time())}

    async def zap(self, hass: HomeAssistant, model: dict, sid: int) -> None:
        tv = model.get("tv", {})
        known = {c["sid"]: c for c in (tv.get("iptv") or {}).get("channels", [])}
        if sid not in known:   # only channels from your own list - the remote cannot send anything else to the TV
            _LOGGER.warning("NOIR IPTV: stream %s is not in the channel list - ignored", sid)
            self._done(sid, False, "Unknown channel")
            return
        self.seq += 1
        mine = self.seq
        entity = tv.get("entity", "")
        end = time.monotonic() + WAIT_ON
        client = None
        while True:   # the TV may be switching on (the remote sent its power key): wait until it is connected
            client = pointer._client(hass, entity)
            if client is not None and client.is_connected() and client.tv_state.is_on:
                break
            if time.monotonic() > end:
                _LOGGER.warning("NOIR IPTV: the TV did not come on within %d s", WAIT_ON)
                self._done(sid, False, "TV not reachable")
                return
            await asyncio.sleep(0.5)
            if mine != self.seq:
                return   # a newer tap took over
        try:
            key = known[sid].get("k") or f"x{sid}"   # TiviBro's own key (a list saved by NOIR before 0.11.53: x<stream id>)
            await client.launch_app_with_params(APP, {"open": {"action": "channel", "key": key}})
        except Exception as err:  # noqa: BLE001 - the TV refused it or went away
            _LOGGER.warning("NOIR IPTV: the TV did not take channel %s: %s", sid, err)
            self._done(sid, False, "TV did not switch")
            return
        if mine == self.seq:
            self._done(sid, True)
