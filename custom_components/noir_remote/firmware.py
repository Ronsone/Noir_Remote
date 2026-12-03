"""NOIR Builder > Updates: the last 5 firmware builds per device (the workflow lists them in history.json next to
the published firmware), and installing a chosen one - also an older one: the device installs any version other
than its own. The chosen build only points the device's update source at that build's manifest; once the device
is back online (link.py) it gets its normal channel again."""
from __future__ import annotations

import logging
import time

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
