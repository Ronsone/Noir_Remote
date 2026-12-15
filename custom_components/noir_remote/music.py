"""Music Assistant on a NOIR device: the rooms (its players), what plays there and your library as tiles.

The device asks for "m:<player>~<tab>~<lib>" in its /states request (player "" = let NOIR pick, tab 0 playlists,
1 radio, 2 albums, 3 search, lib 1 = with the library; tab 3 adds "~<search text, hex>"; an opened playlist or album
adds "~<search, hex>~<its uri, hex>": "lib" is then its songs) and gets a ready-made object - no Music Assistant formats on the device:

    {"sel": "media_player.kitchen",                       the room shown
     "pl": [["media_player.kitchen", "Kitchen", "playing"], ...],
     "np": {"t": title, "a": artist, "st": state, "pos": 12.0, "dur": 215.0, "vol": 40, "sh": 0|1, "rp": "off|all|one",
            "art": picture id},
     "lib": [[name, subtitle, picture id, uri, media type], ...]}

Pictures (cover art, library images) get a short id here; the device fetches them like its other pictures
(/api/noir_remote/img, raw RGB565 at its own size) and this module looks the id up. Only ids made here are served.
"""
from __future__ import annotations

import asyncio
import hashlib
import io
import logging
import time

from PIL import Image

from homeassistant.config_entries import ConfigEntryState
from homeassistant.core import HomeAssistant
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.util import dt as dt_util

from . import images as noir_images

_LOGGER = logging.getLogger(__name__)
MA = "music_assistant"
TABS = ("playlist", "radio", "album")
LIB_TTL, LIB_N = 300, 60          # the library: asked again after 5 minutes, up to 60 tiles (firmware MUS_MAX)
_lib: dict[str, tuple[float, list]] = {}   # tab (or "?" + search) -> (time, rows)
FIND = ("track", "album", "artist", "playlist")   # the search: these, in this order
_art: dict[str, tuple[str, str]] = {}      # picture id -> ("url", url) | ("ent", media_player entity)
_png: dict[tuple, bytes] = {}              # (id, w, h) -> RGB565
last_sel = ""                              # the room last shown on a NOIR music screen (voice plays there)


def _pid(src: str) -> str:
    return hashlib.sha1(src.encode()).hexdigest()[:12]


def _remember(kind: str, src: str, key: str) -> str:
    pid = _pid(key)
    if len(_art) > 400:
        _art.clear()
    _art[pid] = (kind, src)
    return pid


def players(hass: HomeAssistant) -> list[str]:
    """The media players Music Assistant made, in Home Assistant's order - not the ones disabled or hidden in Home
    Assistant, nor the unavailable ones (a player disabled in Music Assistant stays in Home Assistant as unavailable)."""
    reg = er.async_get(hass)
    return sorted(e.entity_id for e in reg.entities.values()
                  if e.platform == MA and e.domain == "media_player" and not e.disabled_by and not e.hidden_by
                  and (st := hass.states.get(e.entity_id)) is not None and st.state != "unavailable")


def art_id(st) -> str:
    """The cover of a media player as a picture id ("" = none) - also for the Now playing tile on Home. The song is part
    of the id: a player whose picture address stays the same for every song still gets each song's own cover."""
    a = st.attributes
    pic = a.get("entity_picture") or ""
    if not pic:
        return ""
    song = "|".join(str(a.get(x) or "") for x in ("media_title", "media_artist", "media_album_name"))
    return _remember("ent", st.entity_id, st.entity_id + "|" + pic + "|" + song)


async def view(hass: HomeAssistant, key: str) -> dict:
    sel, tab, with_lib, find, opened = (key.split("~") + ["", "0", "1", "", ""])[:5]
    try:
        tab_i = max(0, min(len(TABS), int(tab)))
    except ValueError:
        tab_i = 0
    pls = players(hass)
    if not pls:
        return {"pl": [], "sel": "", "np": None, "lib": []}
    if sel not in pls:   # no room chosen yet: the one that plays, else the first
        sel = next((p for p in pls if (s := hass.states.get(p)) and s.state == "playing"), pls[0])
    rows = []
    for p in pls[:8]:
        st = hass.states.get(p)
        rows.append([p, str(st.attributes.get("friendly_name") or p)[:24] if st else p, st.state if st else "unavailable"])
    global last_sel
    last_sel = sel
    out = {"sel": sel, "pl": rows, "np": _now_playing(hass, sel)}
    if with_lib != "0":   # the device asks for the library only when it needs it (a new tab, every 5 minutes)
        uri = _unhex(opened)
        if uri:   # an opened playlist / album: its songs (None: still fetching - the device asks again)
            if (songs := await _soon(hass, "#" + uri, lambda: _tracks(hass, uri, sel))) is not None:
                out["lib"] = [[n, sub, "", u, "track"] for n, sub, u in songs[:LIB_N]]
        elif tab_i < len(TABS):
            out["lib"] = await _library(hass, TABS[tab_i])
        else:
            q = _unhex(find)[:40]
            if not q:
                out["lib"] = []
            elif (found := await _soon(hass, "?" + q.lower(), lambda: _search(hass, q))) is not None:   # None: still searching
                out["lib"] = found
    return out


def _unhex(h: str) -> str:
    try:
        return bytes.fromhex(h).decode("utf-8", "ignore").strip()
    except ValueError:
        return ""


def _now_playing(hass: HomeAssistant, entity: str) -> dict | None:
    st = hass.states.get(entity)
    if st is None:
        return None
    a = st.attributes
    pos = a.get("media_position")
    if isinstance(pos, (int, float)) and st.state == "playing" and (at := a.get("media_position_updated_at")):
        try:
            pos += (dt_util.utcnow() - at).total_seconds()   # where it is now, not when HA last heard
        except TypeError:
            pass
    vol = a.get("volume_level")
    return {"t": str(a.get("media_title") or "")[:60], "a": str(a.get("media_artist") or a.get("media_album_name") or "")[:50],
            "st": st.state, "pos": round(float(pos), 1) if isinstance(pos, (int, float)) else -1,
            "dur": round(float(a["media_duration"]), 1) if isinstance(a.get("media_duration"), (int, float)) else -1,
            "vol": round(vol * 100) if isinstance(vol, (int, float)) else -1,
            "sh": 1 if a.get("shuffle") else 0, "rp": str(a.get("repeat") or "off"),
            "art": art_id(st)}


async def _library(hass: HomeAssistant, kind: str) -> list:
    hit = _lib.get(kind)
    if hit and time.monotonic() - hit[0] < (LIB_TTL if hit[1] else 30):   # nothing yet (Music Assistant starting): soon again
        return hit[1]
    entries = [e for e in hass.config_entries.async_entries(MA) if e.state is ConfigEntryState.LOADED]
    rows: list = []
    if entries:
        data = {"config_entry_id": entries[0].entry_id, "media_type": kind, "limit": LIB_N}
        seen: set = set()
        for fav in ({"favorite": True}, {}):   # favourites at the top, then the rest
            r = None
            for extra in ({"order_by": "last_played_desc"}, {}):   # newest played first; an older Music Assistant: as it comes
                try:
                    r = await hass.services.async_call(MA, "get_library", {**data, **fav, **extra}, blocking=True, return_response=True)
                    break
                except Exception as err:  # noqa: BLE001
                    _LOGGER.warning("NOIR music: library (%s) failed: %s", kind, err)
            for it in (r or {}).get("items", []) or []:
                _add(rows, seen, it, kind)
    _lib[kind] = (time.monotonic(), rows)
    return rows


def _add(rows: list, seen: set, it: dict, kind: str) -> None:
    """One Music Assistant item as a device row: [name, subtitle, picture id, uri, media type]."""
    name, uri = str(it.get("name") or ""), str(it.get("uri") or "")
    if not name or not uri or uri in seen or len(rows) >= LIB_N:
        return
    seen.add(uri)
    arts = it.get("artists") or []
    sub = ", ".join(str(x.get("name") or "") for x in arts if isinstance(x, dict))[:40]
    img = it.get("image") or ""
    pid = _remember("url", img, img) if isinstance(img, str) and img else ""
    rows.append([name[:40], sub, pid, uri, str(it.get("media_type") or kind)])


_finding: dict[str, asyncio.Task] = {}   # searches / song lists that run (the device asks every 2 s and waits only 3 s)


async def _soon(hass: HomeAssistant, key: str, work) -> list | None:
    """The result of work(), or None when it takes longer than 2 s (it goes on; the next request gets it)."""
    task = _finding.get(key)
    if task is None or (task.done() and task.exception() is not None):
        task = _finding[key] = hass.async_create_task(work())
        task.add_done_callback(lambda _t: _finding.pop(key, None))
    try:
        return await asyncio.wait_for(asyncio.shield(task), 2.0)
    except asyncio.TimeoutError:
        return None


async def _search(hass: HomeAssistant, q: str) -> list:
    """Music Assistant's search (also outside your library): songs first, then albums, artists, playlists."""
    hit = _lib.get("?" + q.lower())
    if hit and time.monotonic() - hit[0] < LIB_TTL:
        return hit[1]
    entries = [e for e in hass.config_entries.async_entries(MA) if e.state is ConfigEntryState.LOADED]
    rows: list = []
    if entries:
        try:
            r = await hass.services.async_call(MA, "search", {"config_entry_id": entries[0].entry_id, "name": q,
                                                              "media_type": list(FIND), "limit": 15},
                                               blocking=True, return_response=True)
        except Exception as err:  # noqa: BLE001
            _LOGGER.warning("NOIR music: search failed: %s", err)
            return []   # not kept: try again next time
        seen: set = set()
        for kind in FIND:
            for it in (r or {}).get(kind + "s", []) or []:
                _add(rows, seen, it, kind)
    if len(_lib) > 30:   # old searches go
        for k in [k for k in _lib if k.startswith("?")]:
            _lib.pop(k, None)
    _lib["?" + q.lower()] = (time.monotonic(), rows)
    return rows


MAX_SONGS = 1000   # of one playlist (pages of Music Assistant)


def _mass(hass: HomeAssistant):
    """Music Assistant's own client (the songs of a playlist are not in Home Assistant's actions), or None."""
    for e in hass.config_entries.async_entries(MA):
        if e.state is ConfigEntryState.LOADED and (rd := getattr(e, "runtime_data", None)) is not None:
            return getattr(rd, "mass", None)
    return None


async def _tracks(hass: HomeAssistant, uri: str, player: str = "") -> list[tuple[str, str, str]]:
    """The songs of a playlist or album: [(name, artists, uri)] - kept 5 minutes; [] when it can't be read.
    First Music Assistant's own client (all pages); when that gives nothing, Home Assistant's media browser on the
    player (the route of HA's own Media panel - the first page of a playlist)."""
    hit = _lib.get("#" + uri)
    if hit and time.monotonic() - hit[0] < LIB_TTL:
        return hit[1]
    out: list[tuple[str, str, str]] = []
    why = ""
    if (mass := _mass(hass)) is None:
        why = "no Music Assistant client"
    else:
        try:
            out = await _client_tracks(mass, uri)
            why = "" if out else "Music Assistant gave no songs"
        except Exception as err:  # noqa: BLE001
            why = f"Music Assistant: {type(err).__name__}: {err}"
    if not out and player:
        try:
            out = await _browse_tracks(hass, player, uri)
        except Exception as err:  # noqa: BLE001
            why += f"; media browser: {type(err).__name__}: {err}"
    if not out:
        _LOGGER.warning("NOIR music: no songs for %s (%s)", uri, why or "empty")
        return out   # not kept: try again next time
    if len(_lib) > 30:
        for k in [k for k in _lib if k[:1] in "?#"]:
            _lib.pop(k, None)
    _lib["#" + uri] = (time.monotonic(), out)
    return out


async def _client_tracks(mass, uri: str) -> list[tuple[str, str, str]]:
    item = await mass.music.get_item_by_uri(uri)
    kind = str(getattr(item.media_type, "value", item.media_type))
    if kind == "album":
        songs = list(await mass.music.get_album_tracks(item.item_id, item.provider))
    else:
        songs, page = [], 0
        while len(songs) < MAX_SONGS:
            try:
                got = await mass.music.get_playlist_tracks(item.item_id, item.provider, page=page)
            except TypeError:   # a client without pages: what it gives in one go
                songs = list(await mass.music.get_playlist_tracks(item.item_id, item.provider))
                break
            if not got or (songs and got[0].uri == songs[0].uri):   # the end (or a provider that ignores the page)
                break
            songs += got
            page += 1
    out = []
    for t in songs:
        if getattr(t, "available", True) is not False and getattr(t, "uri", None):
            arts = ", ".join(a.name for a in (getattr(t, "artists", None) or []) if getattr(a, "name", None))
            out.append((str(t.name)[:40], arts[:40], t.uri))
    return out


async def _browse_tracks(hass: HomeAssistant, player: str, uri: str) -> list[tuple[str, str, str]]:
    r = await hass.services.async_call("media_player", "browse_media",
                                       {"entity_id": player, "media_content_id": uri, "media_content_type": "music"},
                                       blocking=True, return_response=True)
    res = (r or {}).get(player)
    if hasattr(res, "as_dict"):
        res = res.as_dict()
    out = []
    for c in (res or {}).get("children") or []:
        if hasattr(c, "as_dict"):
            c = c.as_dict(parent=False)
        title, u = str(c.get("title") or ""), str(c.get("media_content_id") or "")
        if not u:
            continue
        art, _, name = title.partition(" - ") if " - " in title else ("", "", title)   # "Artist - Song"
        out.append((name[:40], art[:40], u))
    return out


async def play(hass: HomeAssistant, entity: str, uri: str, index: int = 0) -> None:
    """Play a playlist / album from its song number index on, in order (Music Assistant's shuffle goes off).
    Like Music Assistant's own "play from here": the playlist itself on the player's queue, starting at that song.
    When that can't be done: the songs from there on as a list (at most 100)."""
    tracks = await _tracks(hass, uri, entity)
    if not tracks:
        _LOGGER.warning("NOIR music: %s has no songs to play", uri)
        return
    index = max(0, min(index, len(tracks) - 1))
    try:
        await hass.services.async_call("media_player", "shuffle_set", {"entity_id": entity, "shuffle": False}, blocking=True)
    except Exception as err:  # noqa: BLE001 - a player without shuffle: play anyway
        _LOGGER.debug("NOIR music: shuffle off failed: %s", err)
    mass, queue = _mass(hass), _queue_id(hass, entity)
    if mass is not None and queue:
        try:
            await mass.player_queues.play_media(queue, media=uri, option="replace", start_item=tracks[index][2])
            return
        except Exception as err:  # noqa: BLE001
            _LOGGER.warning("NOIR music: play %s from song %d failed (%s) - playing the songs as a list", uri, index, err)
    songs = [u for _n, _s, u in tracks[index:index + 100]]
    await hass.services.async_call(MA, "play_media", {"entity_id": entity, "media_id": songs, "enqueue": "replace"},
                                   blocking=False)


def _queue_id(hass: HomeAssistant, entity: str) -> str:
    """Music Assistant's queue of a player entity: its active queue, else the player's own (its unique id)."""
    st = hass.states.get(entity)
    if st is not None and st.attributes.get("active_queue"):
        return str(st.attributes["active_queue"])
    reg = er.async_get(hass).async_get(entity)
    return reg.unique_id if reg is not None and reg.platform == MA else ""


async def rgb565(hass: HomeAssistant, pid: str, w: int, h: int) -> bytes | None:
    """A cover / library picture at the device's size, or None when the id was not made here."""
    src = _art.get(pid)
    if src is None or not (8 <= w <= 2048 and 8 <= h <= 2048):
        return None
    key = (pid, w, h)
    if key in _png:
        return _png[key]
    raw = None
    try:
        if src[0] == "ent":   # the player's own cover (works for local Music Assistant pictures too)
            comp = hass.data.get("media_player")
            ent = comp.get_entity(src[1]) if comp is not None else None
            if ent is not None:
                raw, _ctype = await ent.async_get_media_image()
        else:
            async with async_get_clientsession(hass).get(src[1], timeout=10) as resp:
                if resp.status == 200:
                    raw = await resp.read()
    except Exception as err:  # noqa: BLE001 - no picture: the device keeps its placeholder
        _LOGGER.debug("NOIR music: picture %s failed: %s", pid, err)
    if not raw:
        return None
    data = await hass.async_add_executor_job(lambda: noir_images.to_rgb565(Image.open(io.BytesIO(raw)), w, h))
    if len(_png) > 48:
        _png.clear()
    _png[key] = data
    return data
