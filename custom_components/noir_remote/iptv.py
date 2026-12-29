"""IPTV channel list: your channels on the remote, one tap = the TV jumps there (TiviBro on LG webOS).

The list comes from a ZIP (NOIR IPTV Mapper): channels.json + logos/*.png. NOIR Remote checks it (version 1, size,
file paths, real PNGs), keeps the channels in the Builder model (.storage/noir_remote, local in Home Assistant - never
in the repository) and the logos in <config>/noir_remote/iptv/<id>.png (id = a short hash, one file per picture, even
when several channels share it). The remote gets [stream_id, name, logo id] with its configuration and asks a logo
at its own pixel size (GET /api/noir_remote/img?id=<logo id>, raw RGB565) only when that row comes into view.

Zapping: the remote sends only the stream_id (action noir_remote.iptv_zap). Home Assistant accepts only ids from the
saved list, builds the command itself and sends it through the LG integration:
  ssap://system.launcher/launch {"id": "app.tivibro.tv", "params": {"open": {"action": "channel", "key": "x<id>"}}}
(proven on an LG OLED65B56LA, TiviBro 0.5.10382, with TiviBro open). The remote switches a TV that is off on first
(its own infrared or Home Assistant); this waits until the TV is connected. The outcome goes back in the states
answer ("z:"), so the remote can show a short message when it failed.
"""
from __future__ import annotations

import asyncio
import base64
import hashlib
import io
import json
import logging
from pathlib import Path
import re
import time
import zipfile

import aiohttp
from PIL import Image

from homeassistant.core import HomeAssistant

from . import images as noir_images
from . import pointer

_LOGGER = logging.getLogger(__name__)

APP = "app.tivibro.tv"
MAX_ZIP = 10 * 1024 * 1024          # the upload
MAX_JSON = 2 * 1024 * 1024          # channels.json unpacked
MAX_LOGO = 1024 * 1024              # one logo unpacked
MAX_TOTAL = 60 * 1024 * 1024        # everything unpacked (no zip bombs)
MAX_FILES = 2000
MAX_CHANNELS = 300                  # on the remote: ~15 kB of its configuration
LOGO_SIDE = 96                      # what we keep of a logo (the remote draws 34 px, the wall a little more)
LOGO_PATH = re.compile(r"^logos/[A-Za-z0-9 ._()&+-]{1,100}\.png$", re.IGNORECASE)
ID = re.compile(r"^[0-9a-f]{12}$")
WAIT_ON = 30                        # s: a TV that is switching on gets this long to connect


def folder(hass: HomeAssistant) -> Path:
    return Path(hass.config.path("noir_remote", "iptv"))


class BadZip(ValueError):
    """The ZIP is not a NOIR IPTV Mapper export (the message says why)."""


def _safe(name: str) -> bool:
    """A path inside the ZIP that stays inside it: no absolute path, no "..", no backslashes or drive letters."""
    return bool(name) and not name.startswith(("/", "\\")) and "\\" not in name and ":" not in name \
        and ".." not in name.split("/") and "\x00" not in name


def _logo(raw: bytes, formats: tuple = ("PNG",)) -> bytes:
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


def _read(hass: HomeAssistant, data: bytes) -> list[dict]:
    if len(data) > MAX_ZIP:
        raise BadZip(f"ZIP larger than {MAX_ZIP // (1024 * 1024)} MB")
    try:
        z = zipfile.ZipFile(io.BytesIO(data))
    except zipfile.BadZipFile as err:
        raise BadZip("not a ZIP file") from err
    infos = z.infolist()
    if len(infos) > MAX_FILES:
        raise BadZip("too many files in the ZIP")
    for i in infos:
        if not _safe(i.filename):
            raise BadZip(f"unsafe path in the ZIP: {i.filename[:60]}")
    if sum(i.file_size for i in infos) > MAX_TOTAL:
        raise BadZip("ZIP too large unpacked")
    by_name = {i.filename: i for i in infos if not i.is_dir()}
    if "channels.json" not in by_name:   # zipped as a folder: "<folder>/channels.json" + "<folder>/logos/..."
        tops = [n[: -len("channels.json")] for n in by_name if n.endswith("/channels.json") and n.count("/") == 1]
        if len(tops) == 1:
            by_name = {n[len(tops[0]):]: i for n, i in by_name.items() if n.startswith(tops[0])}
    meta = by_name.get("channels.json")
    if meta is None:
        raise BadZip("channels.json missing")
    if meta.file_size > MAX_JSON:
        raise BadZip("channels.json too large")
    try:
        doc = json.loads(z.read(meta).decode("utf-8"))
    except (ValueError, UnicodeDecodeError) as err:
        raise BadZip("channels.json is not valid JSON") from err
    if not isinstance(doc, dict) or doc.get("version") != 1:
        raise BadZip("channels.json: version must be 1")
    rows = doc.get("channels")
    if not isinstance(rows, list) or not rows:
        raise BadZip("channels.json: no channels")
    out, seen, logos = [], set(), {}
    d = folder(hass)
    d.mkdir(parents=True, exist_ok=True)
    for c in rows:
        if not isinstance(c, dict):
            continue
        sid, name = c.get("stream_id"), str(c.get("name") or "").strip()
        if isinstance(sid, bool) or not isinstance(sid, int) or not 0 < sid < 10 ** 9 or not name or sid in seen:
            continue   # no usable id, no name, or the same channel twice
        seen.add(sid)
        ch = {"sid": sid, "name": name[:40], "cat": str(c.get("category") or "")[:30], "fav": bool(c.get("favorite")), "logo": ""}
        if isinstance(c.get("number"), int) and not isinstance(c.get("number"), bool):
            ch["num"] = c["number"]
        path = c.get("logo")
        if isinstance(path, str) and path:
            if not LOGO_PATH.match(path) or not _safe(path):
                raise BadZip(f"logo path not allowed: {path[:60]}")
            if path not in logos:   # several channels can share one picture: read it once
                info = by_name.get(path)
                if info is None or info.file_size > MAX_LOGO:
                    logos[path] = ""
                else:
                    try:
                        png = _logo(z.read(info))
                    except Exception as err:  # noqa: BLE001 - a broken picture: the channel keeps its name
                        _LOGGER.warning("NOIR IPTV: logo %s skipped: %s", path, err)
                        png = b""
                    lid = hashlib.sha1(png).hexdigest()[:12] if png else ""
                    if png:
                        (d / f"{lid}.png").write_bytes(png)
                    logos[path] = lid
            ch["logo"] = logos[path]
        out.append(ch)
    if not out:
        raise BadZip("channels.json: no usable channels (stream_id and name)")
    return out


async def read_zip(hass: HomeAssistant, data: bytes) -> list[dict]:
    """The checked channels of an upload; its logos are stored. Raises BadZip with the reason."""
    return await hass.async_add_executor_job(_read, hass, data)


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
    """TiviBro's favourites as NOIR's channel list, with their logos (stored here, like a ZIP's)."""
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
            key = known[sid].get("k") or f"x{sid}"   # a TiviBro favourite has its own key; a ZIP's: the stream id
            await client.launch_app_with_params(APP, {"open": {"action": "channel", "key": key}})
        except Exception as err:  # noqa: BLE001 - the TV refused it or went away
            _LOGGER.warning("NOIR IPTV: the TV did not take channel %s: %s", sid, err)
            self._done(sid, False, "TV did not switch")
            return
        if mine == self.seq:
            self._done(sid, True)
