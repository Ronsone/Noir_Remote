"""Voice: "speel <wat dan ook>" ("play <anything>") through Music Assistant - and it keeps playing.

Home Assistant's own music sentence plays what it finds on its own: an artist then often means one song (only the
songs in your library), and after it the music stops. NOIR catches "speel ..." first (the way an automation's
sentence trigger does; the assistant must handle commands locally first when it is an AI agent) and searches:

- a playlist or album with that name: all of it
- an artist: its songs (search results, shuffled; up to 50); too few of them: the artist's radio
- a song: that song, with radio after it (similar music)

It plays on the Music Assistant player in the room of the device you spoke to, else the one that plays, else the room
last chosen on a NOIR music screen.
"""
from __future__ import annotations

import logging
import random
import re

from homeassistant.config_entries import ConfigEntryState
from homeassistant.core import HomeAssistant
from homeassistant.helpers import device_registry as dr, entity_registry as er

from . import music as noir_music

_LOGGER = logging.getLogger(__name__)
KINDS = ("playlist", "artist", "album", "track")   # a name that fits several: in this order
MAX_SONGS = 50
WORDS = {"nl": (("speel {wat}", "speel muziek van {wat}", "speel iets van {wat}", "speel de playlist {wat}",
                 "speel playlist {wat}", "speel het album {wat}", "speel album {wat}", "speel het nummer {wat}"),
                "Ik speel {}", "Ik kan {} niet vinden", "Er is geen speaker van Music Assistant"),
         "en": (("play {wat}", "play music by {wat}", "play something by {wat}", "play the playlist {wat}",
                 "play playlist {wat}", "play the album {wat}", "play album {wat}", "play the song {wat}"),
                "Playing {}", "I can't find {}", "There is no Music Assistant speaker")}


def spoken(name: str) -> str:
    """A name as you'd say it: lower case, letters, digits and single spaces ("Doe Maar!" -> "doe maar")."""
    return re.sub(r"\s+", " ", "".join(c if c.isalnum() else " " for c in (name or "").lower())).strip()


def _artists(it: dict) -> list[str]:
    return [spoken(a.get("name", "")) for a in it.get("artists", []) or [] if isinstance(a, dict)]


def choose(found: dict, said: str) -> tuple[str, dict] | None:
    """The best hit of a Music Assistant search for what was said: (kind, item), or None.
    A name that is exactly what you said wins (playlist, artist, album, song in that order), else the first result."""
    for kind in KINDS:
        for it in found.get(kind + "s", []) or []:
            if spoken(it.get("name", "")) == said:
                return kind, it
    for kind in ("artist", "playlist", "album", "track"):   # nothing exact: the search's own best guess
        items = found.get(kind + "s", []) or []
        if items:
            return kind, items[0]
    return None


def artist_songs(found: dict, name: str) -> list[str]:
    """The uris of the songs in a search that are by this artist (at most MAX_SONGS, shuffled)."""
    songs = [str(it.get("uri")) for it in found.get("tracks", []) or [] if it.get("uri") and name in _artists(it)]
    songs = list(dict.fromkeys(songs))[:MAX_SONGS]
    random.shuffle(songs)
    return songs


def pick_player(hass: HomeAssistant, device_id: str | None) -> str:
    """The Music Assistant player to play on (see the top of this file), or ""."""
    pls = noir_music.players(hass)
    if not pls:
        return ""
    ent_reg, dev_reg = er.async_get(hass), dr.async_get(hass)
    dev = dev_reg.async_get(device_id) if device_id else None
    if dev is not None and dev.area_id:
        for p in pls:
            e = ent_reg.async_get(p)
            pdev = dev_reg.async_get(e.device_id) if e and e.device_id else None
            if e and (e.area_id or (pdev.area_id if pdev else None)) == dev.area_id:
                return p
    for p in pls:
        if (st := hass.states.get(p)) and st.state == "playing":
            return p
    return noir_music.last_sel if noir_music.last_sel in pls else pls[0]


async def _search(hass: HomeAssistant, q: str) -> dict | None:
    entries = [e for e in hass.config_entries.async_entries(noir_music.MA) if e.state is ConfigEntryState.LOADED]
    if not entries:
        return None
    try:
        r = await hass.services.async_call(noir_music.MA, "search", {
            "config_entry_id": entries[0].entry_id, "name": q, "media_type": list(KINDS), "limit": MAX_SONGS},
            blocking=True, return_response=True)
    except Exception as err:  # noqa: BLE001
        _LOGGER.warning("NOIR voice: search for %s failed: %s", q, err)
        return None
    return r or {}


async def play_said(hass: HomeAssistant, said: str, player: str, context=None) -> str | None:
    """Play what was said on player; the name of what plays, or None when nothing was found."""
    found = await _search(hass, said)
    hit = choose(found or {}, spoken(said))
    if hit is None:
        return None
    kind, it = hit
    name, uri = str(it.get("name") or said), str(it.get("uri") or "")
    call = {"entity_id": player, "enqueue": "replace"}
    if kind == "artist":
        songs = artist_songs(found, spoken(name))
        # enough songs: those (up to 50, a few hours); else the artist's radio (its songs and alike) right away
        call.update({"media_id": songs, "media_type": "track"} if len(songs) >= 5 else
                    {"media_id": uri, "media_type": "artist", "radio_mode": True})
    elif kind == "track":
        call.update({"media_id": uri, "media_type": "track", "radio_mode": True})
        if artists := it.get("artists"):
            name = f"{name} - {artists[0].get('name', '')}".strip(" -")
    else:   # a playlist or an album: all of it
        call.update({"media_id": uri, "media_type": kind})
    _LOGGER.info("NOIR voice: %s %s on %s (%s)", kind, name, player,
                 f"{len(call['media_id'])} songs" if isinstance(call["media_id"], list) else call["media_id"])
    await hass.services.async_call(noir_music.MA, "play_media", call, blocking=False, context=context)
    return name


async def _register(hass: HomeAssistant, sentences: list[str], action):
    """Attach sentences the way an automation's sentence trigger does (works on every Home Assistant version)."""
    from homeassistant.components.conversation import trigger as conv_trigger
    return await conv_trigger.async_attach_trigger(
        hass, {"platform": "conversation", "command": sentences}, action,
        {"domain": "noir_remote", "name": "NOIR voice", "home_assistant_start": False, "variables": {},
         "trigger_data": {"id": "noir", "idx": "0", "alias": None}})


def start(hass: HomeAssistant):
    """Catch "speel ..." from now on. Returns the stop function."""
    lang = "nl" if (hass.config.language or "").lower().startswith("nl") else "en"
    sentences, ok, missing, no_player = WORDS[lang]
    detach: list = []

    async def action(run_variables, context=None):
        from homeassistant.helpers.script import ScriptRunResult
        trig = (run_variables or {}).get("trigger") or {}
        said = str((trig.get("slots") or {}).get("wat") or "").strip()
        player = pick_player(hass, trig.get("device_id"))
        if not player:
            text = no_player
        else:
            name = await play_said(hass, said, player, context) if said else None
            text = ok.format(name) if name else missing.format(said)
        return ScriptRunResult(conversation_response=text, service_response=None, variables={})

    async def attach() -> None:
        try:
            detach.append(await _register(hass, list(sentences), action))
            _LOGGER.info("NOIR voice: '%s' plays through Music Assistant", sentences[0])
        except Exception as err:  # noqa: BLE001
            _LOGGER.warning("NOIR voice: sentences failed: %s", err)

    hass.async_create_task(attach())

    def stop() -> None:
        while detach:
            try:
                detach.pop()()
            except Exception:  # noqa: BLE001
                pass
    return stop
