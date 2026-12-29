"""NOIR Remote - the lists of TiviBro, straight from TiviBro on the TV.

TiviBro (an IPTV app for LG webOS) has a "phone app connection": a small server on the TV (TCP 47810) that its phone
app talks to. Home Assistant talks to it the same way (docs/wiki/Phone-app-protocol.md in ohmybahgosh/TiviBro):

- Pairing, once: TiviBro shows a 12-character code on the TV; the user types it in NOIR Builder. The code never crosses
  the network (PBKDF2 + HMAC proofs both ways); the TV answers with a key of our own, encrypted under the code.
- Then every request is signed with that key (HMAC-SHA256), and every answer is checked against the TV's signature.
- GET /v1/lineup: the channel list exactly as TiviBro shows it, with your own filtering: groups (name + channel keys)
  and channels (name, number, logo, favourite). TiviBro has to be open for a fresh list; the last one is kept here.
- POST /v1/play {k}: play that channel (TiviBro is opened first when it is closed).

The pairing (TV address, our phone id and key) and the last list are kept in <config>/noir_remote/ - never in the
repository and never in the configuration that goes to the remotes. The remote only gets group names and channel
names, a page at a time, and sends back positions; Home Assistant plays only channels from the list it holds.
"""
from __future__ import annotations

import asyncio
import base64
import hashlib
import hmac
import json
import logging
import os
import re
import secrets
import time
from typing import Any

import aiohttp

from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession

_LOGGER = logging.getLogger(__name__)

PORT = 47810
KDF_ITER = 100000
PAGE = 50                 # channels per answer to the remote (its answers are at most 24 kB)
MAX_GROUPS = 200          # list names sent to the remote
MAX_LINEUP = 48 * 1024 * 1024
TIMEOUT = aiohttp.ClientTimeout(total=20)
HOST = re.compile(r"^[A-Za-z0-9.\-]{1,253}(:\d{2,5})?$")
CODE_OK = re.compile(r"^[A-Z0-9]{12}$")
PHONE_NAME = "NOIR Remote (Home Assistant)"


class TiviBroError(Exception):
    """Something to show the user, in plain words."""


def _hmac(key: bytes, text: str) -> str:
    return hmac.new(key, text.encode(), hashlib.sha256).hexdigest()


def _sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def one_line(text: Any, n: int) -> str:
    """TiviBro's names can hold line breaks ("NETHERLANDS\nGENERAL"): one line, the parts joined by " · "."""
    parts = [" ".join(x.split()) for x in re.split(r"[\r\n]+", str(text or ""))]
    return " \u00b7 ".join(x for x in parts if x)[:n]


def norm_code(code: str) -> str:
    return re.sub(r"[^A-Z0-9]", "", str(code or "").upper())


def _split(host: str) -> tuple[str, int]:
    host = str(host or "").strip()
    if not HOST.match(host):
        raise TiviBroError("Enter the TV's address, e.g. 192.168.1.20")
    if ":" in host:
        h, p = host.rsplit(":", 1)
        return h, int(p)
    return host, PORT


def _folder(hass: HomeAssistant) -> str:
    return hass.config.path("noir_remote")


class TiviBro:
    """The pairing, the last list, and the calls."""

    def __init__(self, hass: HomeAssistant) -> None:
        self.hass = hass
        self.cred: dict[str, Any] = {}     # host, port, tv {id, name}, phone, key (base64), offset (ms)
        self.lineup: dict[str, Any] = {}   # rev, at, groups [{id, name, keys}], channels {k: [name, num, fav]}
        self.state = {"n": 0, "ok": 1, "msg": ""}   # the last play, for the remote (like the zapper's "z:")
        self.seq = 0
        self._loaded = False

    # ---- storage (outside the repository) ----
    def _path(self, name: str) -> str:
        return os.path.join(_folder(self.hass), name)

    def _load_sync(self) -> None:
        for name, attr in (("tivibro.json", "cred"), ("tivibro_lineup.json", "lineup")):
            try:
                with open(self._path(name), encoding="utf-8") as f:
                    v = json.load(f)
                if isinstance(v, dict):
                    setattr(self, attr, v)
            except (OSError, ValueError):
                pass

    def _save_sync(self, name: str, value: dict) -> None:
        os.makedirs(_folder(self.hass), exist_ok=True)
        p = self._path(name)
        tmp = p + ".tmp"
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)   # the key: readable by Home Assistant only
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(value, f, ensure_ascii=False, separators=(",", ":"))
        os.replace(tmp, p)

    def _remove_sync(self) -> None:
        for name in ("tivibro.json", "tivibro_lineup.json"):
            try:
                os.remove(self._path(name))
            except OSError:
                pass

    async def load(self) -> None:
        if not self._loaded:
            self._loaded = True
            await self.hass.async_add_executor_job(self._load_sync)

    @property
    def paired(self) -> bool:
        return bool(self.cred.get("key") and self.cred.get("phone"))

    def status(self) -> dict:
        g = self.lineup.get("groups") or []
        return {"paired": self.paired, "host": self.cred.get("host", ""), "tv": (self.cred.get("tv") or {}).get("name", ""),
                "groups": len(g), "channels": len(self.lineup.get("channels") or {}), "at": self.lineup.get("at", 0),
                "names": [[x["name"], len(x["keys"])] for x in g[:MAX_GROUPS]]}

    # ---- HTTP ----
    async def _raw(self, host: str, port: int, method: str, path: str, data: bytes | None = None,
                   headers: dict | None = None) -> tuple[int, bytes, dict]:
        s = async_get_clientsession(self.hass)
        h = {"Content-Type": "application/json"} if data is not None else {}
        h.update(headers or {})
        try:
            async with s.request(method, f"http://{host}:{port}{path}", data=data, headers=h, timeout=TIMEOUT) as r:
                # The whole body: content.read(n) returns only what has arrived so far, and a large channel list
                # comes in pieces - its signature then never matched ("not signed by this TV").
                parts, size = [], 0
                async for chunk in r.content.iter_chunked(65536):
                    size += len(chunk)
                    if size > MAX_LINEUP:
                        raise TiviBroError("The channel list is too large")
                    parts.append(chunk)
                return r.status, b"".join(parts), {k.lower(): v for k, v in r.headers.items()}
        except (aiohttp.ClientError, asyncio.TimeoutError) as err:
            raise TiviBroError("TiviBro does not answer on the TV (is the phone app connection on?)") from err

    async def _hello(self, host: str, port: int) -> dict:
        st, body, _ = await self._raw(host, port, "GET", "/v1/hello")
        try:
            j = json.loads(body)
        except ValueError:
            j = None
        if st != 200 or not isinstance(j, dict) or j.get("app") != "TiviBro":
            raise TiviBroError("No TiviBro at that address")
        return j

    async def call(self, method: str, path: str, body: dict | None = None) -> dict:
        if not self.paired:
            raise TiviBroError("Not paired with TiviBro")
        c = self.cred
        key = base64.b64decode(c["key"])
        data = b"" if body is None else json.dumps(body, separators=(",", ":")).encode()
        t = int(time.time() * 1000) + int(c.get("offset", 0))
        nonce = base64.b64encode(secrets.token_bytes(18)).decode()
        sig = _hmac(key, f"tivibro-req-v1\n{method}\n{path}\n{t}\n{nonce}\n{_sha(data)}")
        hdr = {"X-TiviBro-Phone": c["phone"], "X-TiviBro-Time": str(t), "X-TiviBro-Nonce": nonce, "X-TiviBro-Sig": sig}
        st, raw, rh = await self._raw(c["host"], int(c["port"]), method, path, None if body is None else data, hdr)
        try:
            j = json.loads(raw) if raw else {}
        except ValueError:
            j = {}
        if rh.get("x-tivibro-sig") != _hmac(key, f"tivibro-res-v1\n{nonce}\n{st}\n{_sha(raw)}"):
            # The one answer the TV can't sign is "unpaired" (it forgot us): say so, but keep the pairing until the
            # user decides - anyone on the network could send that.
            if isinstance(j, dict) and j.get("code") == "unpaired":
                raise TiviBroError("TiviBro no longer knows NOIR: pair again in NOIR Builder")
            raise TiviBroError("The answer was not signed by this TV")
        if isinstance(j, dict) and j.get("code") == "clock" and j.get("now"):   # our clock is off: follow the TV's
            c["offset"] = int(j["now"]) - int(time.time() * 1000)
            await self.hass.async_add_executor_job(self._save_sync, "tivibro.json", c)
            return await self.call(method, path, body)
        if st >= 400:
            raise TiviBroError(str((j or {}).get("error") or f"TiviBro said no ({st})")[:120])
        return j if isinstance(j, dict) else {}

    # ---- pairing ----
    async def pair(self, host: str, code: str) -> dict:
        h, p = _split(host)
        code = norm_code(code)
        if not CODE_OK.match(code):
            raise TiviBroError("The code has 12 letters and digits (as shown on the TV)")
        hello = await self._hello(h, p)
        tv_id = str(hello.get("id", ""))
        kp = await self.hass.async_add_executor_job(
            hashlib.pbkdf2_hmac, "sha256", code.encode(), f"tivibro-pair-v1:{tv_id}".encode(), KDF_ITER, 32)
        nonce = base64.b64encode(secrets.token_bytes(18)).decode()
        body = {"nonce": nonce, "phone": {"name": PHONE_NAME, "model": "Home Assistant", "platform": "noir"},
                "proof": _hmac(kp, f"tivibro-pair-v1\n{tv_id}\n{nonce}\n{PHONE_NAME}")}
        st, raw, _ = await self._raw(h, p, "POST", "/v1/pair", json.dumps(body).encode())
        try:
            j = json.loads(raw)
        except ValueError:
            j = {}
        if st != 200 or not j.get("ok"):
            why = {"closed": "No pairing code on the TV (or it ran out): start pairing in TiviBro again",
                   "wrong": "Wrong code", "full": "TiviBro already has 12 phones", "busy": "Too many tries: wait a minute"}
            raise TiviBroError(why.get(j.get("code"), str(j.get("error") or f"Pairing failed ({st})")))
        phone = str(j.get("phone", ""))
        if not hmac.compare_digest(str(j.get("proof", "")), _hmac(kp, f"tivibro-paired-v1\n{phone}\n{nonce}")):
            raise TiviBroError("The TV did not prove it knows the code - not this TV?")
        from cryptography.hazmat.primitives.ciphers.aead import AESGCM  # noqa: PLC0415 - Home Assistant ships it
        k = j.get("key") or {}
        try:
            key = AESGCM(kp).decrypt(base64.b64decode(k["iv"]), base64.b64decode(k["data"]) + base64.b64decode(k["tag"]),
                                     f"tivibro-key-v1\n{phone}".encode())
        except Exception as err:  # noqa: BLE001 - a broken or forged answer
            raise TiviBroError("The TV's key could not be read") from err
        tv = j.get("tv") or {}
        self.cred = {"host": h, "port": p, "tv": {"id": str(tv.get("id", tv_id)), "name": str(tv.get("name", ""))[:40]},
                     "phone": phone, "key": base64.b64encode(key).decode(),
                     "offset": int(hello.get("now", 0)) - int(time.time() * 1000) if hello.get("now") else 0}
        self.lineup = {}
        await self.hass.async_add_executor_job(self._save_sync, "tivibro.json", self.cred)
        _LOGGER.info("NOIR TiviBro: paired with %s (%s)", self.cred["tv"]["name"] or h, h)
        try:
            await self.refresh()
        except TiviBroError as err:   # paired; the list comes when TiviBro is open
            _LOGGER.info("NOIR TiviBro: no list yet: %s", err)
        return self.status()

    async def forget(self) -> None:
        if self.paired:
            try:
                await self.call("POST", "/v1/forget", {})
            except TiviBroError:
                pass
        self.cred, self.lineup = {}, {}
        await self.hass.async_add_executor_job(self._remove_sync)

    # ---- the list ----
    async def refresh(self, tries: int = 8, whole: bool = False) -> dict:
        """Ask TiviBro for its list (it may take a moment to make it). The last list stays when TiviBro is closed.
        whole: the whole list even when it did not change (a list stored by an older NOIR has no logo addresses)."""
        for _ in range(tries):
            j = await self.call("GET", f"/v1/lineup?rev={0 if whole else int(self.lineup.get('rev', 0))}")
            if j.get("same") or j.get("closed"):
                if j.get("closed") and not self.lineup:
                    raise TiviBroError("Open TiviBro on the TV once, so NOIR can read its lists")
                return self.status()
            if "groups" in j:
                self._keep(j)
                await self.hass.async_add_executor_job(self._save_sync, "tivibro_lineup.json", self.lineup)
                if not j.get("pending"):
                    return self.status()
            await asyncio.sleep(1.0)
        return self.status()

    def _keep(self, j: dict) -> None:
        chans = {}
        for c in j.get("channels") or []:
            if isinstance(c, dict) and isinstance(c.get("k"), str) and c["k"]:
                fav = 1 if c.get("fav") else 0
                logo = str(c.get("logo") or "")
                # the logo's address only for favourites (NOIR shows logos for those; 30,000 addresses add up)
                ok = (logo.startswith(("http://", "https://")) and len(logo) <= 1000) or \
                    (logo.startswith("data:image/") and len(logo) <= 300_000)   # a logo set on the TV itself
                chans[c["k"]] = [one_line(c.get("n"), 60), one_line(c.get("num"), 6), fav] + ([logo] if fav and ok else [])
        groups = []
        for g in j.get("groups") or []:
            if not isinstance(g, dict):
                continue
            keys = [k for k in (g.get("keys") or []) if isinstance(k, str) and k in chans]
            if keys:
                groups.append({"id": str(g.get("id", ""))[:80], "name": one_line(g.get("name"), 60) or "?", "keys": keys})
        favs = [k for k, v in chans.items() if v[2]]
        if favs and not any(g["id"] == "fav" for g in groups):   # TiviBro's favourites first, as on the TV
            groups.insert(0, {"id": "fav", "name": "Favorieten", "keys": favs})
        self.lineup = {"rev": int(j.get("rev", 0)), "at": int(time.time()), "groups": groups, "channels": chans}

    def favourites(self) -> list[dict]:
        """TiviBro's favourites in its order: [{"k", "name", "num", "logo_url"}] (NOIR's own channel list)."""
        ch = self.lineup.get("channels") or {}
        fav = next((g for g in self.lineup.get("groups") or [] if g["id"] == "fav"), None)
        keys = fav["keys"] if fav else [k for k, v in ch.items() if v[2]]
        return [{"k": k, "name": ch[k][0], "num": ch[k][1], "logo_url": ch[k][3] if len(ch[k]) > 3 else ""}
                for k in keys if k in ch]

    # ---- for the remote ----
    def names(self) -> dict:
        g = self.lineup.get("groups") or []
        return {"v": int(self.lineup.get("rev", 0)), "l": [one_line(x["name"], 60) for x in g[:MAX_GROUPS]]}

    def page(self, gi: int, off: int) -> dict:
        g = self.lineup.get("groups") or []
        if not 0 <= gi < len(g):
            return {"v": int(self.lineup.get("rev", 0)), "g": gi, "o": 0, "n": 0, "c": []}
        keys = g[gi]["keys"]
        ch = self.lineup.get("channels") or {}
        off = max(0, min(off, max(0, len(keys) - 1)))
        rows = [[ch[k][0], ch[k][1]] for k in keys[off:off + PAGE] if k in ch]
        return {"v": int(self.lineup.get("rev", 0)), "g": gi, "o": off, "n": len(keys), "c": rows}

    async def play(self, rev: int, gi: int, i: int) -> None:
        """Play channel i of list gi - only from the list Home Assistant holds (the remote sends positions)."""
        g = self.lineup.get("groups") or []
        if rev != int(self.lineup.get("rev", 0)) or not 0 <= gi < len(g) or not 0 <= i < len(g[gi]["keys"]):
            self._done(False, "List changed")
            return
        k = g[gi]["keys"][i]
        self.seq += 1
        mine = self.seq
        last = ""
        for _ in range(15):   # the TV may be switching on (the remote sent power): TiviBro's helper answers once it is up
            try:
                await self.call("POST", "/v1/play", {"k": k})
                if mine == self.seq:
                    self._done(True)
                return
            except TiviBroError as err:
                last = str(err)
                if "does not answer" not in last:
                    break
            await asyncio.sleep(2.0)
            if mine != self.seq:
                return
        _LOGGER.warning("NOIR TiviBro: could not play %s: %s", (self.lineup.get("channels") or {}).get(k, ["?"])[0], last)
        self._done(False, "TV not reachable" if "does not answer" in last else "TV did not switch")

    def _done(self, ok: bool, msg: str = "") -> None:
        self.state = {"n": self.state["n"] + 1, "ok": int(ok), "msg": msg[:40]}
