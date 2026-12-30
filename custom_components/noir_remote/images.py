"""Your own pictures on the remote: tile art and the background, uploaded in the NOIR Builder or made there by an AI.

Stored once in <config>/noir_remote/images/<id>.png (id = a short hash of the picture). A NOIR device asks for a
picture at exactly the pixel size it draws it (GET /api/noir_remote/img?k=&id=&w=&h=) and gets raw RGB565 (little
endian, w*h*2 bytes) - nothing to decode on the device. The Builder gets small JPEG thumbnails over the websocket.
"""
from __future__ import annotations

import base64
import hashlib
import io
from pathlib import Path
import re

from PIL import Image, ImageOps

from homeassistant.core import HomeAssistant

MAX_SIDE = 1600          # what we keep of an upload
MAX_BYTES = 12 * 1024 * 1024
ID = re.compile(r"^[0-9a-f]{12}$")
_cache: dict[tuple, bytes] = {}


def folder(hass: HomeAssistant) -> Path:
    return Path(hass.config.path("noir_remote", "images"))


def _save(hass: HomeAssistant, raw: bytes) -> str:
    img = Image.open(io.BytesIO(raw))
    img = ImageOps.exif_transpose(img)
    # A logo with a see-through background (e.g. a white NPO logo on transparent): convert("RGB") alone throws the
    # transparency away and keeps whatever colour hides behind it - often white, so white on white. Lay it on black,
    # the colour behind the tiles.
    if img.mode in ("RGBA", "LA", "PA") or (img.mode == "P" and "transparency" in img.info):
        rgba = img.convert("RGBA")
        bg = Image.new("RGB", rgba.size, (0, 0, 0))
        bg.paste(rgba, mask=rgba.getchannel("A"))
        img = bg
    img = img.convert("RGB")
    img.thumbnail((MAX_SIDE, MAX_SIDE))
    out = io.BytesIO()
    img.save(out, "PNG", optimize=True)
    data = out.getvalue()
    pid = hashlib.sha1(data).hexdigest()[:12]
    d = folder(hass)
    d.mkdir(parents=True, exist_ok=True)
    (d / f"{pid}.png").write_bytes(data)
    return pid


async def save(hass: HomeAssistant, b64: str) -> str:
    raw = base64.b64decode(b64.split(",", 1)[-1])
    if len(raw) > MAX_BYTES:
        raise ValueError("picture too large")
    return await hass.async_add_executor_job(_save, hass, raw)


def _open(hass: HomeAssistant, pid: str) -> Image.Image | None:
    if not ID.match(pid or ""):
        return None
    p = folder(hass) / f"{pid}.png"
    return Image.open(p).convert("RGB") if p.exists() else None


def _rgb565(hass: HomeAssistant, pid: str, w: int, h: int, whole: bool = False) -> bytes | None:
    key = (pid, w, h, whole)
    if key in _cache:
        return _cache[key]
    img = _open(hass, pid)
    if img is None:
        return None
    if len(_cache) > 64:
        _cache.clear()
    _cache[key] = to_rgb565(img, w, h, whole)
    return _cache[key]


def to_rgb565(img: Image.Image, w: int, h: int, whole: bool = False) -> bytes:
    """Raw RGB565, little endian, exactly w x h - what the device draws as it is.

    whole=False: fill w x h, crop what sticks out (a background). whole=True: the whole picture as big as fits, centred
    on black (an icon or logo on a tile: nothing cut off, the right size whatever was uploaded).
    """
    img = img.convert("RGB")
    if whole:
        f = min(w / img.width, h / img.height)
        sw, sh = max(1, round(img.width * f)), max(1, round(img.height * f))
        canvas = Image.new("RGB", (w, h), (0, 0, 0))
        canvas.paste(img.resize((sw, sh), Image.Resampling.LANCZOS), ((w - sw) // 2, (h - sh) // 2))
        img = canvas
    else:
        img = ImageOps.fit(img, (w, h), Image.Resampling.LANCZOS)
    px = img.tobytes()
    out = bytearray(w * h * 2)
    for i in range(w * h):
        r, g, b = px[3 * i], px[3 * i + 1], px[3 * i + 2]
        v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        out[2 * i] = v & 0xFF
        out[2 * i + 1] = v >> 8
    return bytes(out)


async def rgb565(hass: HomeAssistant, pid: str, w: int, h: int, whole: bool = False) -> bytes | None:
    if not (8 <= w <= 2048 and 8 <= h <= 2048):
        return None
    return await hass.async_add_executor_job(_rgb565, hass, pid, w, h, whole)


def _thumb(hass: HomeAssistant, pid: str) -> str:
    img = _open(hass, pid)
    if img is None:
        return ""
    img.thumbnail((320, 320))
    out = io.BytesIO()
    img.save(out, "JPEG", quality=80)
    return "data:image/jpeg;base64," + base64.b64encode(out.getvalue()).decode()


async def thumbs(hass: HomeAssistant, ids: list[str]) -> dict[str, str]:
    out = {}
    for pid in ids[:60]:
        t = await hass.async_add_executor_job(_thumb, hass, pid)
        if t:
            out[pid] = t
    return out
