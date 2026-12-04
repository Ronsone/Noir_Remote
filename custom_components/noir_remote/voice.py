"""Voice: "speel <playlist>" ("play <playlist>") for your favourite Music Assistant playlists.

NOIR registers one fixed sentence per favourite playlist with Home Assistant's Assist, the same way an automation
with a sentence trigger does. Speech-to-Phrase (local speech recognition, fixed sentences only) learns these
sentences when its add-on starts - restart it after you change your favourites. The playlist plays on the Music
Assistant player in the room of the device you spoke to, else the one that plays, else the room last chosen on a
NOIR music screen.
"""
from __future__ import annotations

from datetime import timedelta
import logging
import re

from homeassistant.config_entries import ConfigEntryState
from homeassistant.core import HomeAssistant
from homeassistant.helpers import device_registry as dr, entity_registry as er
from homeassistant.helpers.event import async_call_later, async_track_time_interval

from . import music as noir_music

_LOGGER = logging.getLogger(__name__)
INTERVAL = timedelta(minutes=30)   # favourites are read again
MAX_PLAYLISTS = 40
WORDS = {"nl": ("speel {}", "speel playlist {}", "speel de playlist {}", "Ik speel {}"),
         "en": ("play {}", "play playlist {}", "play the playlist {}", "Playing {}")}


def spoken(name: str) -> str:
    """A playlist name as a sentence part: lower case, letters, digits and single spaces ("Top 50 - NL" -> "top 50 nl")."""
    return re.sub(r"\s+", " ", "".join(c if c.isalnum() else " " for c in name.lower())).strip()


async def favourites(hass: HomeAssistant) -> list[tuple[str, str]] | None:
    """[(name, uri)] of your favourite playlists; None when Music Assistant is not there (yet)."""
    entries = [e for e in hass.config_entries.async_entries(noir_music.MA) if e.state is ConfigEntryState.LOADED]
    if not entries:
        return None
    try:
        r = await hass.services.async_call(noir_music.MA, "get_library", {
            "config_entry_id": entries[0].entry_id, "media_type": "playlist", "favorite": True,
            "limit": MAX_PLAYLISTS}, blocking=True, return_response=True)
    except Exception as err:  # noqa: BLE001
        _LOGGER.warning("NOIR voice: favourite playlists failed: %s", err)
        return None
    out = []
    for it in (r or {}).get("items", []) or []:
        name, uri = str(it.get("name") or ""), str(it.get("uri") or "")
        if name and uri:
            out.append((name, uri))
    return out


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


async def _register(hass: HomeAssistant, sentence: str, action):
    """Attach a sentence the way an automation's sentence trigger does (works on every Home Assistant version)."""
    from homeassistant.components.conversation import trigger as conv_trigger
    return await conv_trigger.async_attach_trigger(
        hass, {"platform": "conversation", "command": [sentence]}, action,
        {"domain": "noir_remote", "name": "NOIR voice", "home_assistant_start": False, "variables": {},
         "trigger_data": {"id": "noir", "idx": "0", "alias": None}})


def start(hass: HomeAssistant):
    """Read the favourites now and every 30 minutes and keep the sentences up to date. Returns the stop function."""
    lang = "nl" if (hass.config.language or "").lower().startswith("nl") else "en"
    words = WORDS[lang]
    detach: list = []
    current: list[tuple[str, str]] = []
    retry: list = []   # the pending "try again soon"

    def make_action(name: str, uri: str):
        async def action(run_variables, context=None):
            trig = (run_variables or {}).get("trigger") or {}
            player = pick_player(hass, trig.get("device_id"))
            if not player:
                return None
            _LOGGER.info("NOIR voice: %s on %s", name, player)
            await hass.services.async_call(noir_music.MA, "play_media", {
                "entity_id": player, "media_id": uri, "media_type": "playlist", "enqueue": "replace"},
                blocking=False, context=context)
            from homeassistant.helpers.script import ScriptRunResult
            return ScriptRunResult(conversation_response=words[3].format(name), service_response=None, variables={})
        return action

    def unregister() -> None:
        while detach:
            try:
                detach.pop()()
            except Exception:  # noqa: BLE001
                pass

    async def refresh(*_) -> None:
        nonlocal current
        while retry:
            retry.pop()()
        favs = await favourites(hass)
        if favs is None:   # Music Assistant not ready: try again soon, keep what we have
            retry.append(async_call_later(hass, 120, lambda _now: hass.async_create_task(refresh())))
            return
        if favs == current:
            return
        unregister()
        seen: set[str] = set()
        for name, uri in favs:
            said = spoken(name)
            if not said or said in seen:
                continue
            seen.add(said)
            action = make_action(name, uri)
            for form in words[:3]:
                try:
                    detach.append(await _register(hass, form.format(said), action))
                except Exception as err:  # noqa: BLE001
                    _LOGGER.warning("NOIR voice: sentence for %s failed: %s", name, err)
        current = favs
        _LOGGER.info("NOIR voice: %d playlists can be started by voice (%s)", len(seen), words[0].format("..."))

    hass.async_create_task(refresh())
    stop_timer = async_track_time_interval(hass, refresh, INTERVAL)

    def stop() -> None:
        stop_timer()
        while retry:
            retry.pop()()
        unregister()
    return stop
