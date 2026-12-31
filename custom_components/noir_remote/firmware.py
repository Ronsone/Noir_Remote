"""NOIR Builder > Updates: the last 5 firmware builds per device (the workflow lists them in history.json next to
the published firmware), and installing a chosen one - also an older one: the device installs any version other
than its own. The chosen build only points the device's update source at that build's manifest; once the device
is back online (link.py) it gets its normal channel again."""
from __future__ import annotations

import asyncio
import logging
import os
import re
import time

from aiohttp import web
from homeassistant.components.http import HomeAssistantView

from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession

from .const import BOARDS

_LOGGER = logging.getLogger(__name__)
SITE = "https://ronsone.github.io/Noir_Remote/firmware"
_cache: dict[str, tuple[float, list]] = {}


def base(board: str) -> str:
    folder = BOARDS.get(board, {}).get("folder", "")
    return f"{SITE}/{folder}" if folder else SITE


def manifest(board: str, version: str) -> str:
    return f"{base(board)}/v/{version}/manifest.json"


# ---- Local mirror (the wall panel) -----------------------------------------------------------------------------------
# The wall panel's own download from GitHub failed again and again (ESP_ERR_HTTP_CONNECT, "Error reading data: -1"
# while 6.5 MB came in over TLS). Home Assistant fetches the build from GitHub itself, keeps it on disk and gives it
# to the panel over plain HTTP in the house. The md5 in the manifest is GitHub's, so the panel still checks every
# byte. Only public files under SITE, by a fixed pattern - nothing else can be asked for.
LOCAL = "/api/noir_remote/fw"
MIRRORED = {"crowpanel101"}   # boards that get their updates through Home Assistant
_PATH = re.compile(r"^(?:[a-z]+/)?(?:beta/|v/[0-9A-Za-z.\-]+/)?(?:manifest\.json|firmware\.ota\.bin)$")
_locks: dict[str, asyncio.Lock] = {}


def local(host: str, url: str) -> str:
    """A SITE URL as the same file through Home Assistant (http://host/api/noir_remote/fw/...)."""
    if not url.startswith(SITE + "/") or not host or "x.x" in host:
        return url
    return f"http://{host}{LOCAL}/{url[len(SITE) + 1:]}"


def builtin(board: str) -> str:
    """The stable channel's manifest (the URL built into the firmware)."""
    return f"{base(board)}/manifest.json"


class MirrorView(HomeAssistantView):
    url = LOCAL + "/{path:.+}"
    name = "api:noir_remote:fw"
    requires_auth = False   # public files (GitHub Pages); the device has no HA token

    async def get(self, request: web.Request, path: str) -> web.StreamResponse:
        hass = request.app["hass"]
        if not _PATH.match(path) or ".." in path:
            return web.Response(status=404)
        src = f"{SITE}/{path}"
        session = async_get_clientsession(hass)
        if path.endswith("manifest.json"):   # small and changes with every build: always fresh
            try:
                async with session.get(src, timeout=20) as r:
                    body = await r.read()
                    return web.Response(status=r.status, body=body, content_type="application/json",
                                        headers={"Cache-Control": "no-store"})
            except Exception as err:  # noqa: BLE001
                _LOGGER.warning("NOIR firmware mirror: %s failed: %s", src, err)
                return web.Response(status=502)
        folder = hass.config.path(".storage", "noir_remote_fw")
        # a test build keeps its name (beta/) while its content changes: the file name carries the manifest's md5
        md5 = ""
        try:
            async with session.get(src.rsplit("/", 1)[0] + "/manifest.json", timeout=20) as r:
                md5 = str(((await r.json(content_type=None)).get("builds") or [{}])[0].get("ota", {}).get("md5", ""))
        except Exception as err:  # noqa: BLE001
            _LOGGER.warning("NOIR firmware mirror: manifest for %s failed: %s", src, err)
        if not re.fullmatch(r"[0-9a-f]{32}", md5):
            return web.Response(status=502)
        file = os.path.join(folder, md5 + ".bin")
        lock = _locks.setdefault(md5, asyncio.Lock())
        async with lock:
            if not os.path.exists(file):
                tmp = file + ".part"
                try:
                    await hass.async_add_executor_job(lambda: os.makedirs(folder, exist_ok=True))
                    async with session.get(src, timeout=600) as r:
                        if r.status != 200:
                            return web.Response(status=r.status)
                        data = await r.read()
                    import hashlib
                    if hashlib.md5(data).hexdigest() != md5:
                        _LOGGER.warning("NOIR firmware mirror: %s does not match its md5", src)
                        return web.Response(status=502)

                    def write() -> None:
                        with open(tmp, "wb") as f:
                            f.write(data)
                        os.replace(tmp, file)
                        old = sorted((os.path.join(folder, n) for n in os.listdir(folder) if n.endswith(".bin")),
                                     key=os.path.getmtime)
                        for o in old[:-3]:   # keep the last three builds
                            os.remove(o)
                    await hass.async_add_executor_job(write)
                    _LOGGER.info("NOIR firmware mirror: %s ready (%d bytes)", path, len(data))
                except Exception as err:  # noqa: BLE001
                    _LOGGER.warning("NOIR firmware mirror: %s failed: %s", src, err)
                    return web.Response(status=502)
        return web.FileResponse(file, headers={"Cache-Control": "no-store", "Content-Type": "application/octet-stream"})


async def history(hass: HomeAssistant, board: str) -> list[dict]:
    """[{v, ch: stable|test, date, commit}] newest first; [] when none is published yet."""
    url = f"{base(board)}/history.json"
    hit = _cache.get(url)
    if hit and time.monotonic() - hit[0] < 300:
        return hit[1]
    out: list[dict] = []
    try:
        async with async_get_clientsession(hass).get(url, timeout=10) as r:
            if r.status == 200:
                data = await r.json(content_type=None)
                out = [{"v": str(x.get("v", "")), "ch": str(x.get("ch", "")), "date": str(x.get("date", ""))}
                       for x in data if isinstance(x, dict) and x.get("v")][:5]
    except Exception as err:  # noqa: BLE001 - no list = the Builder shows only the normal update
        _LOGGER.warning("NOIR firmware list %s failed: %s", url, err)
        return hit[1] if hit else []
    _cache[url] = (time.monotonic(), out)
    return out


_apps: list = [0.0, []]   # (time, list) of the app's releases


async def app_releases(hass: HomeAssistant) -> list[dict]:
    """The last 5 releases of NOIR Remote on GitHub [{v: tag, ch: stable|test, date}] - HACS installs a release by its
    tag. [] when GitHub cannot be reached (the Builder then shows only the normal update)."""
    if _apps[1] and time.monotonic() - _apps[0] < 300:
        return _apps[1]
    url = "https://api.github.com/repos/Ronsone/Noir_Remote/releases?per_page=5"
    try:
        async with async_get_clientsession(hass).get(url, timeout=10, headers={"Accept": "application/vnd.github+json"}) as r:
            if r.status != 200:
                raise ValueError(f"HTTP {r.status}")
            data = await r.json(content_type=None)
    except Exception as err:  # noqa: BLE001
        _LOGGER.warning("NOIR app versions failed: %s", err)
        return _apps[1]
    out = [{"v": str(x.get("tag_name", "")), "ch": "test" if x.get("prerelease") else "stable",
            "date": str(x.get("published_at") or "")} for x in data if isinstance(x, dict) and x.get("tag_name") and not x.get("draft")][:5]
    _apps[0], _apps[1] = time.monotonic(), out
    return out
