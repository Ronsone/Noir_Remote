"""Voice: "speel <wat dan ook>" ("play <anything>") through Music Assistant - and it keeps playing.

Home Assistant's own music sentence plays what it finds on its own: an artist then often means one song (only the
songs in your library), and after it the music stops. NOIR catches "speel ..." first (the way an automation's
sentence trigger does; the assistant must handle commands locally first when it is an AI agent) and searches:

- a playlist or album with that name: all of it
- an artist: its songs (search results, shuffled; up to 25; the first plays at once, the rest is added after it)
- a song: that song, with radio (similar music) added once it plays

The TV's sources from the NOIR Builder (PS5, Netflix, ...) get their own fixed sentences: "zet de tv op ps5",
"zet de ps5 aan", "start de ps5", "ga naar ps5" (and "speel ps5"): the TV goes on and to that source, the speaker too.
Fixed, not "zet {anything} aan", so "zet de lamp aan" still goes to Home Assistant.

Music plays on the Music Assistant player in the room of the device you spoke to, else the one that plays, else the room
last chosen on a NOIR music screen.
"""
from __future__ import annotations

import asyncio
from datetime import timedelta
import logging
import random
import re
import time

from homeassistant.config_entries import ConfigEntryState
from homeassistant.core import HomeAssistant
from homeassistant.helpers import device_registry as dr, entity_registry as er
from homeassistant.helpers.event import async_track_time_interval

from . import dock as noir_dock
from . import music as noir_music
from .const import DOMAIN, PROFILES

_LOGGER = logging.getLogger(__name__)
KINDS = ("playlist", "artist", "album", "track")   # a name that fits several: in this order
MAX_SONGS = 25   # an artist: this many of its songs (the search asks for this many of each kind)
WORDS = {"nl": (("speel {wat}", "speel muziek van {wat}", "speel iets van {wat}", "speel de playlist {wat}",
                 "speel playlist {wat}", "speel het album {wat}", "speel album {wat}", "speel het nummer {wat}"),
                "Ik speel {}", "Ik kan {} niet vinden", "Er is geen speaker van Music Assistant"),
         "en": (("play {wat}", "play music by {wat}", "play something by {wat}", "play the playlist {wat}",
                 "play playlist {wat}", "play the album {wat}", "play album {wat}", "play the song {wat}"),
                "Playing {}", "I can't find {}", "There is no Music Assistant speaker")}


TV_WORDS = {"nl": ("zet [de] tv op [de] {}", "[zet] [de] tv naar [de] {}", "zet [de] {} aan", "start [de] {}",
                    "ga naar [de] {}", "schakel [de] tv [om] naar [de] {}", "[de] {} aan", "Ik zet de tv op {}"),
            "en": ("[switch|turn|put] [the] tv (to|on) [the] {}", "turn on [the] {}", "turn [the] {} on", "start [the] {}",
                   "go to [the] {}", "switch to [the] {}", "{} on", "Switching the TV to {}")}
NUMBER_WORDS = ({"0": "nul", "1": "een", "2": "twee", "3": "drie", "4": "vier", "5": "vijf", "6": "zes", "7": "zeven",
                 "8": "acht", "9": "negen", "10": "tien"},
                {"0": "zero", "1": "one", "2": "two", "3": "three", "4": "four", "5": "five", "6": "six", "7": "seven",
                 "8": "eight", "9": "nine", "10": "ten"})
LOGO_SAID = {"playstation": ("playstation", "playstation 5"), "xbox": ("xbox",), "nintendo": ("switch", "nintendo")}


def spoken(name: str) -> str:
    """A name as you'd say it: lower case, letters, digits and single spaces ("Doe Maar!" -> "doe maar")."""
    return re.sub(r"\s+", " ", "".join(c if c.isalnum() else " " for c in (name or "").lower())).strip()


def bare(name: str) -> str:
    """spoken(), without "the" / "de" / "het" in front ("The Offspring" and "offspring" are the same)."""
    return re.sub(r"^(the|de|het) ", "", spoken(name))


def _artists(it: dict) -> list[str]:
    return [spoken(a.get("name", "")) for a in it.get("artists", []) or [] if isinstance(a, dict)]


def choose(found: dict, said: str) -> tuple[str, dict] | None:
    """The best hit of a Music Assistant search for what was said: (kind, item), or None.
    A name that is exactly what you said wins (playlist, artist, album, song in that order), else the first result."""
    for kind in KINDS:
        for it in found.get(kind + "s", []) or []:
            if bare(it.get("name", "")) == bare(said):
                return kind, it
    for kind in ("artist", "playlist", "album", "track"):   # nothing exact: the search's own best guess
        items = found.get(kind + "s", []) or []
        if items:
            return kind, items[0]
    return None


def artist_songs(found: dict, name: str) -> list[str]:
    """The uris of the songs in a search that are by this artist (at most MAX_SONGS, shuffled)."""
    name = bare(name)
    songs = [str(it.get("uri")) for it in found.get("tracks", []) or []
             if it.get("uri") and name in [bare(a) for a in _artists(it)]]
    songs = list(dict.fromkeys(songs))[:MAX_SONGS]
    random.shuffle(songs)
    return songs


def _tv(hass: HomeAssistant) -> dict:
    nd = hass.data.get(DOMAIN)
    return (getattr(nd, "model", None) or {}).get("tv") or {}


def tv_names(app: dict) -> list[str]:
    """The ways to say a TV source: its name ("PS5" -> "ps5", "ps 5"), and for some logos the console's name."""
    out = []
    for n in (app.get("name", ""), app.get("source", "")):
        n = spoken(n)
        for v in (n, re.sub(r"(?<=[a-z])(?=\d)|(?<=\d)(?=[a-z])", " ", n)):
            if v and len(v) <= 30 and v not in out:
                out.append(v)
    for v in LOGO_SAID.get(str(app.get("logo", "")), ()):
        if v not in out:
            out.append(v)
    # digits as words too: speech to text writes "ps vijf" / "ps five" as often as "ps5"
    for v in list(out):
        if re.search(r"\d", v):
            for words in NUMBER_WORDS:
                w = re.sub(r"\d+", lambda m: words.get(m.group(), m.group()), re.sub(r"(?<=[a-z])(?=\d)", " ", v))
                if w not in out and len(w) <= 30:
                    out.append(w)
    return out


def tv_app(hass: HomeAssistant, said: str) -> dict | None:
    """The TV source that was said ("de ps5" too), or None."""
    said = re.sub(r"^(de|het|the|naar|to) ", "", spoken(said))
    for app in _tv(hass).get("apps") or []:
        if said in tv_names(app):
            return app
    return None


async def _dock_on(hass: HomeAssistant, tv: dict) -> None:
    """The TV's infrared On through the NOIR Dock, when there is one and the TV has an infrared profile."""
    p = PROFILES.get(tv.get("profile", ""))
    if not p:
        return
    c = p.get("codes", {})
    cmd = c.get("power_on", c.get("power", -1))
    if p.get("protocol") != "nec" or cmd < 0:
        return
    try:
        if await noir_dock.send_nec(hass, int(p["address"]), int(cmd)):
            _LOGGER.info("NOIR voice: TV on by infrared through the dock")
    except Exception as err:  # noqa: BLE001 - Home Assistant's own turn_on already went
        _LOGGER.debug("NOIR voice: dock not reached: %s", err)


async def tv_to(hass: HomeAssistant, app: dict, context=None) -> None:
    """TV on and to the source, the TV speaker to the TV (as the remote does)."""
    tv = _tv(hass)
    ent, speaker, sp_src = tv.get("entity", ""), tv.get("speaker", ""), tv.get("speaker_source", "")
    if not ent:
        return
    st = hass.states.get(ent)
    if st is None or st.state in ("off", "standby", "unavailable", "unknown"):
        await _dock_on(hass, tv)   # a TV that Home Assistant cannot wake (LG off for long): its infrared On via the dock
        try:
            await hass.services.async_call("media_player", "turn_on", {"entity_id": ent}, blocking=True, context=context)
        except Exception as err:  # noqa: BLE001 - e.g. webOS without a turn-on automation: the dock did it
            _LOGGER.debug("NOIR voice: turn_on of %s: %s", ent, err)
        await asyncio.sleep(4)   # a TV takes a moment before it takes a source
    await hass.services.async_call("media_player", "select_source", {"entity_id": ent, "source": app["source"]},
                                   blocking=False, context=context)
    if speaker:
        await hass.services.async_call("media_player", "select_source" if sp_src else "turn_on",
                                       {"entity_id": speaker, **({"source": sp_src} if sp_src else {})},
                                       blocking=False, context=context)
    _LOGGER.info("NOIR voice: TV %s to %s", ent, app["source"])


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


async def _search(hass: HomeAssistant, q: str, library_only: bool) -> dict | None:
    entries = [e for e in hass.config_entries.async_entries(noir_music.MA) if e.state is ConfigEntryState.LOADED]
    if not entries:
        return None
    try:
        r = await hass.services.async_call(noir_music.MA, "search", {
            "config_entry_id": entries[0].entry_id, "name": q, "media_type": list(KINDS), "limit": MAX_SONGS,
            "library_only": library_only}, blocking=True, return_response=True)
    except Exception as err:  # noqa: BLE001
        _LOGGER.warning("NOIR voice: search for %s failed: %s", q, err)
        return None
    return r or {}


def _exact(found: dict, said: str) -> bool:
    return any(bare(it.get("name", "")) == bare(said) for k in KINDS for it in found.get(k + "s", []) or [])


async def play_said(hass: HomeAssistant, said: str, player: str, context=None) -> str | None:
    """Play what was said on player; the name of what plays, or None when nothing was found.
    It starts with just what was found (quick, like Home Assistant's own way); once that plays, more is added behind it:
    the artist's other songs, or radio (similar music) after a song. Radio straight away waits until Music Assistant has
    made the whole list - that took minutes."""
    t0 = time.monotonic()
    found = await _search(hass, said, True) or {}   # your library first: quick
    where = "library"
    if not _exact(found, said):                     # not there by that name: the music services too
        found = await _search(hass, said, False) or found
        where = "everywhere"
    t_search = time.monotonic() - t0
    hit = choose(found, said)
    if hit is None:
        _LOGGER.info("NOIR voice: nothing found for %s (search %.1f s)", said, t_search)
        return None
    kind, it = hit
    name, uri = str(it.get("name") or said), str(it.get("uri") or "")
    first = {"entity_id": player, "enqueue": "replace", "media_id": uri, "media_type": kind}
    after: dict | None = None
    if kind == "artist":
        songs = artist_songs(found, name)
        if songs:   # one of its songs at once, the others behind it
            first.update({"media_id": songs[0], "media_type": "track"})
            if len(songs) > 1:
                after = {"media_id": songs[1:], "media_type": "track"}
        else:       # no songs in the search: the artist itself (Music Assistant picks its songs)
            after = None
    elif kind == "track":
        after = {"media_id": uri, "media_type": "track", "radio_mode": True}   # similar music after it
        if artists := it.get("artists"):
            name = f"{name} - {artists[0].get('name', '')}".strip(" -")
    _LOGGER.info("NOIR voice: %s %s on %s (%s; search %.1f s in %s)", kind, name, player, first["media_id"], t_search, where)

    async def go() -> None:
        t1 = time.monotonic()
        try:
            await hass.services.async_call(noir_music.MA, "play_media", first, blocking=True, context=context)
            _LOGGER.info("NOIR voice: playing after %.1f s", time.monotonic() - t1)
            if after:
                await hass.services.async_call(noir_music.MA, "play_media", {"entity_id": player, "enqueue": "add", **after},
                                               blocking=True, context=context)
                _LOGGER.info("NOIR voice: more queued after %.1f s", time.monotonic() - t1)
        except Exception as err:  # noqa: BLE001
            _LOGGER.warning("NOIR voice: play %s failed: %s", name, err)
    hass.async_create_task(go())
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
    tv_words = TV_WORDS[lang]
    detach: list = []
    tv_detach: list = []
    tv_now: list = []   # the source names the sentences were made for

    async def action(run_variables, context=None):
        from homeassistant.helpers.script import ScriptRunResult
        trig = (run_variables or {}).get("trigger") or {}
        said = str((trig.get("slots") or {}).get("wat") or "").strip()
        if (app := tv_app(hass, said)) is not None:   # "speel ps5": the TV source, not music
            hass.async_create_task(tv_to(hass, app, context))
            return ScriptRunResult(conversation_response=tv_words[-1].format(app["name"]), service_response=None,
                                   variables={})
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

    def tv_action(app: dict):
        async def action(run_variables, context=None):
            from homeassistant.helpers.script import ScriptRunResult
            hass.async_create_task(tv_to(hass, app, context))
            return ScriptRunResult(conversation_response=tv_words[-1].format(app["name"]), service_response=None,
                                   variables={})
        return action

    async def tv_refresh(*_) -> None:
        """Sentences for the TV sources as they are in the NOIR Builder now (checked every 2 minutes)."""
        apps = [a for a in _tv(hass).get("apps") or [] if a.get("source")]
        names = [(a["source"], tuple(tv_names(a))) for a in apps]
        if names == tv_now:
            return
        while tv_detach:
            try:
                tv_detach.pop()()
            except Exception:  # noqa: BLE001
                pass
        for app in apps:
            forms = [f.format(n) for n in tv_names(app) for f in tv_words[:-1]]
            if not forms:
                continue
            try:
                tv_detach.append(await _register(hass, forms, tv_action(app)))
            except Exception as err:  # noqa: BLE001
                _LOGGER.warning("NOIR voice: sentences for %s failed: %s", app.get("name"), err)
        tv_now[:] = names
        _LOGGER.info("NOIR voice: TV sources by voice: %s", ", ".join(n for _s, ns in names for n in ns[:1]))

    hass.async_create_task(attach())
    hass.async_create_task(tv_refresh())
    stop_timer = async_track_time_interval(hass, tv_refresh, timedelta(minutes=2))

    def stop() -> None:
        stop_timer()
        while tv_detach:
            try:
                tv_detach.pop()()
            except Exception:  # noqa: BLE001
                pass
        while detach:
            try:
                detach.pop()()
            except Exception:  # noqa: BLE001
                pass
    return stop
