"""Smart heating / cooling (NOIR Builder > Airco > Smart heating): airco or central heating, whichever is cheapest.

Every 5 minutes, with the settings of model["smart"]:
- In the window (workdays from "work", weekends from "weekend", until "end") the room goes to "warm" degrees.
  Per quarter it compares the price of one kWh of heat: gas / (9.77 kWh/m3 x 90 %) against power / COP of the airco
  (COP from the outside temperature, Mitsubishi Heavy SRK35ZS: 4.26 at +7, 2.40 at -10). The airco heats when it is
  cheaper; the central heating joins in only when the airco does not make it alone (30 minutes less than 0.3 degree
  warmer, or more than 3 degrees too cold). Warm (the target): off, on again 0.5 below.
- Before the window: preheating with the airco from the cheapest hour of the 3 hours before (EnergyZero's prices).
- Outside the window: central heating 7 degrees, airco off.
- Net negative power price: the airco at its limit (heat 30 / cool 18), also when nobody is home; heating 7.
- Summer (outside 20 degrees or more, or the room 24 or more): in the window the airco cools to "cool" degrees.
- The remote / wall panel buttons work as overrides for today: the heating set to 15 or more (Thuis 20, Eco 18) =
  the window starts now with that temperature; set to 8 or less (Uit 7, Alles uit) = no window today.
- Missing room temperature: nothing happens. Missing prices: central heating only, on the window.
Commands only go out when NOIR's own choice changes: you can still change the airco by hand in between.
The state is in sensor.noir_slim_verwarmen (what it does and why).
Saved this year (sensor.noir_bespaard): per tick the airco's heat x (gas heat price - power / COP). The airco's power
comes from "ac_power" (a W / kW or kWh sensor, e.g. the airco's own ESP module or a plug) or is estimated.
"""
from __future__ import annotations

import asyncio
import logging
from datetime import datetime, timedelta

from homeassistant.helpers.storage import Store
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers.event import async_call_later, async_track_time_interval
from homeassistant.util import dt as dt_util

_LOGGER = logging.getLogger(__name__)
SAVED = "sensor.noir_bespaard"
# estimated heat of the airco without a power sensor (kW): pushing (the room cold) / keeping it warm - SRK35ZS: 4.0
# kW rated (0.9-5.0)
EST_PUSH_KW, EST_KEEP_KW = 2.0, 0.8   # cautious: an inverter airco runs mostly at part load
STATUS = "sensor.noir_slim_verwarmen"
OFF_T = 7.0
GAS_KWH = 9.77 * 0.9                  # heat from one m3 of gas
COP = ((-10.0, 2.40), (7.0, 4.26))    # SRK35ZS (Eurovent): heating COP at -10 and +7 outside
AC_HEAT_MAX, AC_COOL_MIN = 30, 18
# The airco measures at its indoor unit (high on the wall, in its own warm air): set to the target it soon thinks it
# is warm enough and blows softly. While the room (the room sensor) is cold it gets a higher setpoint and more fan.
AC_BACK = 0.45                        # warm: off, on again this much below the target (19.55 = "19,5" on screen at 20)
AC_PUSH = 2                           # degrees above the target while the room is more than 0.3 degree too cold
FAN_HARD, FAN_SOFT = "4", "Auto"      # fan more than 1 degree too cold / otherwise (NOIR Airco fan modes)
AWAY_T = 12.0                         # away (Weg): enough against frost, damp and for the plants
BACK_HM = "10:00"                     # the day you come back: warm from here
# what it does now, in sensor.noir_slim_verwarmen (the screens get the code and say it in their own language)
LABEL = {"idle": "buiten venster", "ac": "airco", "ac_cv": "airco + CV", "cv": "CV", "pre": "voorverwarmen",
         "cool": "koelen", "neg": "negatieve stroomprijs", "noroom": "geen kamertemperatuur", "away": "weg", "warm": "warm genoeg"}


def clean(s: dict | None) -> dict:
    s = s if isinstance(s, dict) else {}
    ent = lambda k, doms: str(s.get(k, "")) if str(s.get(k, "")).split(".")[0] in doms else ""   # noqa: E731
    hm = lambda k, d: str(s.get(k, d)) if _hm(str(s.get(k, d))) is not None else d               # noqa: E731

    def num(k, d, lo, hi):
        try:
            return max(lo, min(hi, round(float(s.get(k, d)) * 2) / 2))
        except (TypeError, ValueError):
            return d
    return {"on": bool(s.get("on")), "room": ent("room", ("sensor",)), "outside": ent("outside", ("weather", "sensor")),
            "price": ent("price", ("sensor",)), "gas": ent("gas", ("sensor",)), "cv": ent("cv", ("climate",)),
            "airco": ent("airco", ("climate",)), "ac_power": ent("ac_power", ("sensor",)), "warm": num("warm", 20.0, 15, 24), "cool": num("cool", 20.0, 18, 28),
            "mode": str(s.get("mode")) if s.get("mode") in ("smart", "heat", "cool") else "smart",
            "away": bool(s.get("away")), "away_until": _date(s.get("away_until")),
            "work": hm("work", "15:00"), "weekend": hm("weekend", "13:00"), "end": hm("end", "23:30")}


def _date(v) -> str:
    """"YYYY-MM-DD" (the Builder's date field) or ""."""
    try:
        return datetime.strptime(str(v), "%Y-%m-%d").strftime("%Y-%m-%d")
    except ValueError:
        return ""


def _hm(v: str) -> int | None:
    try:
        h, m = v.split(":")
        return int(h) * 60 + int(m) if 0 <= int(h) < 24 and 0 <= int(m) < 60 else None
    except ValueError:
        return None


def cop(outside: float | None) -> float:
    (t0, c0), (t1, c1) = COP
    if outside is None:
        return c0
    return max(2.0, min(4.8, c0 + (outside - t0) * (c1 - c0) / (t1 - t0)))


class Smart:
    def __init__(self, hass: HomeAssistant, get_model, persist=None) -> None:
        self.hass, self.get, self.persist = hass, get_model, persist   # persist: keeps the model (away switched off)
        self.sent_cv: float | None = None      # what NOIR last set
        self.sent_ac: tuple | None = None
        self.override: tuple | None = None     # (date, temperature) - the buttons; temperature None = no window today
        self.boost = False
        self.ac_since: list = []   # (time, room) while the airco heats alone: is it getting warmer?
        self.rest = False   # the airco is off because the room is warm
        self.cv_rest = False   # ... and the heating
        self.view: dict = {}
        self.view_code = ""   # the last decision (logged when it changes)                   # for the screens: what it does now (row())
        self.prices: list[tuple[datetime, float]] = []
        self.prices_at: datetime | None = None
        self._stop = []
        self.store = Store(hass, 1, "noir_remote.saved")
        self.saved = {"year": 0, "eur": 0.0, "kwh": 0.0}   # this year: euros saved, kWh of heat from the airco
        self.last_t: datetime | None = None
        self.last_e: float | None = None   # the airco's energy sensor (kWh) at the last tick

    async def _load(self, *_) -> None:
        d = await self.store.async_load()
        if isinstance(d, dict) and d.get("year"):
            self.saved = {"year": int(d["year"]), "eur": float(d.get("eur", 0)), "kwh": float(d.get("kwh", 0))}
        self._show_saved()

    def reset_saved(self) -> None:
        self.saved = {"year": dt_util.now().year, "eur": 0.0, "kwh": 0.0}
        self._show_saved()
        self.hass.async_create_task(self.store.async_save(self.saved))

    def _show_saved(self) -> None:
        self.hass.states.async_set(SAVED, round(self.saved["eur"], 2), {
            "friendly_name": "NOIR Bespaard dit jaar", "unit_of_measurement": "EUR", "icon": "mdi:piggy-bank",
            "year": self.saved["year"], "heat_airco_kwh": round(self.saved["kwh"], 1)})

    def _count(self, s: dict, now: datetime, ac: tuple, room: float, warm: float, price, gas, outside) -> None:
        """What the airco's heat saved since the last tick against the same heat from gas."""
        dt_h = 0.0 if self.last_t is None else min(600.0, (now - self.last_t).total_seconds()) / 3600
        self.last_t = now
        e_now = None
        st = self.hass.states.get(s["ac_power"]) if s["ac_power"] else None
        unit = (st.attributes.get("unit_of_measurement") or "") if st else ""
        if st and unit in ("kWh", "Wh"):
            e_now = self._f(s["ac_power"])
            e_now = None if e_now is None else e_now / (1000 if unit == "Wh" else 1)
        e_prev, self.last_e = self.last_e, e_now
        if now.year != self.saved["year"]:
            self.saved = {"year": now.year, "eur": 0.0, "kwh": 0.0}
        if dt_h <= 0 or ac[0] != "heat" or price is None or gas is None:
            return
        unit_st = self.hass.states.get(s["airco"]) if s["airco"] else None
        if unit_st and (unit_st.state != "heat" or unit_st.attributes.get("hvac_action") in ("idle", "off")):
            return   # the airco is not heating after all (an airco that reports it, e.g. its own ESP module)
        c = cop(outside)
        if e_now is not None and e_prev is not None:   # an energy sensor: power used since the last tick
            el = max(0.0, e_now - e_prev)
        elif st and unit in ("W", "kW"):   # a power sensor
            w = self._f(s["ac_power"])
            el = 0.0 if w is None else w / (1000 if unit == "W" else 1) * dt_h
        else:   # estimated from what NOIR asked
            el = (EST_PUSH_KW if room < warm - 0.3 else EST_KEEP_KW) * dt_h / c
        heat = el * c
        self.saved["kwh"] += heat
        self.saved["eur"] += heat * gas / GAS_KWH - el * price
        self._show_saved()
        self.hass.async_create_task(self.store.async_save(self.saved))

    def start(self):
        self._stop.append(async_call_later(self.hass, 5, self._load))
        self._stop.append(async_track_time_interval(self.hass, self._tick, timedelta(minutes=5)))
        self._stop.append(async_call_later(self.hass, 30, self._tick))
        return self.stop

    @callback
    def stop(self) -> None:
        for s in self._stop:
            s()
        self._stop.clear()

    def poke(self) -> None:   # settings saved: decide again now
        self.sent_cv = self.sent_ac = None
        self.hass.async_create_task(self._tick())

    # ---- inputs ----
    def _f(self, ent: str, attr: str | None = None) -> float | None:
        st = self.hass.states.get(ent) if ent else None
        if st is None:
            return None
        v = st.attributes.get(attr) if attr else st.state
        try:
            return float(v)
        except (TypeError, ValueError):
            return None

    def _outside(self, ent: str) -> float | None:
        return self._f(ent, "temperature") if ent.startswith("weather.") else self._f(ent)

    async def _forecast(self, now: datetime) -> None:
        """EnergyZero's hourly prices for today and tomorrow (refreshed every hour). Only the shape matters."""
        if self.prices_at and now - self.prices_at < timedelta(hours=1):
            return
        self.prices_at = now
        entries = self.hass.config_entries.async_entries("energyzero")
        if not entries or not self.hass.services.has_service("energyzero", "get_energy_prices"):
            return
        start = dt_util.start_of_local_day(now)
        try:
            r = await self.hass.services.async_call("energyzero", "get_energy_prices", {
                "config_entry": entries[0].entry_id, "start": start.isoformat(), "end": (start + timedelta(days=2)).isoformat(),
                "incl_vat": True}, blocking=True, return_response=True)
            self.prices = [(dt_util.parse_datetime(p["timestamp"]), float(p["price"])) for p in (r or {}).get("prices", [])]
        except Exception as err:  # noqa: BLE001
            _LOGGER.debug("NOIR smart: no EnergyZero prices: %s", err)

    # ---- the decision ----
    def _window(self, s: dict, now: datetime) -> tuple[datetime, datetime]:
        day = dt_util.start_of_local_day(now)
        start = _hm(s["weekend"] if now.weekday() >= 5 else s["work"])
        return day + timedelta(minutes=start), day + timedelta(minutes=_hm(s["end"]))

    def _preheat(self, now: datetime, start: datetime) -> bool:
        """From the cheapest hour of the 3 hours before the window."""
        hours = [(t, p) for t, p in self.prices if t and start - timedelta(hours=3) <= t < start]
        if not hours:
            return False
        first = min(hours, key=lambda x: x[1])[0]
        return first <= now < start

    def set(self, mode: str | None = None, target: float | None = None) -> None:
        """From the screens (service noir_remote.smart): today's temperature (Thuis / Eco / - +; 8 or less = no window
        today). A temperature of 9 or more ends away (Weg)."""
        if target is not None:
            t = float(target)
            self.override = (dt_util.now().date(), None if t <= 8 else max(15.0, min(28.0, t)))
            if t > 8:
                self._away(False)   # Thuis / Eco / - +: you are home
        self.poke()

    def _away(self, on: bool) -> None:
        sm = self.get().setdefault("smart", {})
        if bool(sm.get("away")) == on and (on or not sm.get("away_until")):
            return
        sm["away"], sm["away_until"] = on, ("" if not on else sm.get("away_until", ""))
        if self.persist:
            self.hass.async_create_task(self.persist())

    def row(self) -> list:
        """For the screens (states key "k:"): [mode, code, target, cv works, airco works, window start, heating entity,
        away, away until "dd-mm", [power, gas, heat airco, heat gas, cop, outside]]."""
        s = clean(self.get().get("smart"))
        if not s["on"] or not s["cv"]:
            return []
        cv = self.hass.states.get(s["cv"])
        ac = self.hass.states.get(s["airco"]) if s["airco"] else None
        return [s["mode"], self.view.get("code", ""), self.view.get("target", s["warm"]),
                bool(cv and cv.attributes.get("hvac_action") == "heating"),
                bool(ac and ac.state not in ("off", "unavailable", "unknown")), self.view.get("start", ""), s["cv"],
                self.view.get("away", False), self.view.get("until", ""), self.view.get("p", [])]

    async def _tick(self, *_) -> None:
        s = clean(self.get().get("smart"))
        if not s["on"]:
            self.hass.states.async_set(STATUS, "uit", {"friendly_name": "NOIR Slim verwarmen"})
            return
        now = dt_util.now()
        room, outside = self._f(s["room"]), self._outside(s["outside"])
        price, gas = self._f(s["price"]), self._f(s["gas"])
        await self._forecast(now)
        cv_t = self._f(s["cv"], "temperature")
        # someone else changed the heating (Home Assistant, an older remote): today's plan follows it
        if cv_t is not None and self.sent_cv is not None and abs(cv_t - self.sent_cv) > 0.2:
            self.override = (now.date(), cv_t if cv_t >= 15 else None if cv_t <= 8 else cv_t)
            self.sent_cv = cv_t
            _LOGGER.info("NOIR smart: heating set to %s by hand - today's plan follows it", cv_t)
        if self.override and self.override[0] != now.date():
            self.override = None
        mode = s["mode"]
        start, end = self._window(s, now)
        today = now.strftime("%Y-%m-%d")
        if s["away_until"] and s["away_until"] < today:   # back: away is over
            self._away(False)
            s["away_until"] = ""
        away = s["away"] or (s["away_until"] > today)
        if s["away_until"] == today and not s["away"]:   # the day you come back: away until 10:00, then warm
            start = min(start, dt_util.start_of_local_day(now) + timedelta(minutes=_hm(BACK_HM)))
            away = now < start and not self.override
        warm = s["cool"] if mode == "cool" else s["warm"]
        in_win = start <= now < end
        if self.override:
            in_win = self.override[1] is not None and now < end
            warm = self.override[1] or warm
        self.view = {"target": AWAY_T if away else warm, "start": f"{start:%H:%M}", "away": away,
                     "until": f"{s['away_until'][8:10]}-{s['away_until'][5:7]}" if s["away_until"] else ""}
        c = cop(outside)   # the prices behind the choice, for the wall's price panel
        self.view["p"] = [price, gas, None if price is None else round(price / c, 3), None if gas is None else round(gas / GAS_KWH, 3),
                          round(c, 2), outside]
        info = {"friendly_name": "NOIR Slim verwarmen", "mode": mode, "room": room, "outside": outside, "price": price,
                "window": f"{start:%H:%M}-{end:%H:%M}", "target": warm}
        if room is None:
            self.view["code"] = "noroom"
            self.hass.states.async_set(STATUS, LABEL["noroom"], info)
            return
        ac, cv, code = ("off", None), OFF_T, "idle"
        boost, self.boost = self.boost, False
        rest, self.rest = self.rest, False   # only kept while the airco keeps heating
        cv_rest, self.cv_rest = self.cv_rest, False
        summer = (outside is not None and outside >= 20) or room >= 24
        if away:   # Weg: the heating low all day, the airco off - except free power
            cv, code = AWAY_T, "away"
            if price is not None and price < 0:
                ac = ("cool", AC_COOL_MIN) if summer else ("heat", AC_HEAT_MAX)
        elif mode == "cool":   # Koelen: the airco cools in the window, the heating stays off
            if in_win:
                ac, code = ("cool", int(round(warm))), "cool"
        elif mode == "heat":   # Verwarmen: only the central heating, as before
            if in_win:
                cv, code = warm, "cv"
        elif price is not None and price < 0:
            ac = ("cool", AC_COOL_MIN) if summer else ("heat", AC_HEAT_MAX)
            code = "neg"
        elif in_win and summer:
            ac, code = ("cool", int(round(s["cool"]))), "cool"
        elif in_win or self._preheat(now, start):
            if price is None or gas is None:
                if in_win:
                    cv, code = warm, "cv"
            else:
                c_ac, c_gas = price / cop(outside), gas / GAS_KWH
                info.update(heat_airco=round(c_ac, 3), heat_gas=round(c_gas, 3), cop=round(cop(outside), 2))
                if c_ac < c_gas:
                    self.boost = (boost and room < warm - 0.3) or (in_win and self._slow(now, room, warm))
                    ac, cv = self._ac_heat(room, warm, rest), (warm if self.boost and in_win else OFF_T)
                    code = ("ac_cv" if self.boost else "ac" if ac[0] != "off" else "warm") if in_win else "pre"
                elif in_win:
                    cv, code = warm, "cv"
        # the heating like the airco: at 7 once the room is warm (the target), on again below the target - 0.5
        if cv == warm and code in ("cv", "ac_cv") and (room >= warm or (cv_rest and room > warm - AC_BACK)):
            self.cv_rest, cv = True, OFF_T
            code = "warm" if code == "cv" else "ac"
        if code != self.view_code:
            _LOGGER.info("NOIR smart: %s -> %s (room %s, target %s, power %s, gas %s)", self.view_code, code, room, warm, price, gas)
            self.view_code = code
        self.view["code"] = code
        self.view["p"].append(round(self.saved["eur"], 2))
        self.hass.states.async_set(STATUS, LABEL[code], {**info, "code": code})
        self._count(s, now, ac, room, warm, price, gas, outside)
        await self._apply(s, ac, cv)

    def _slow(self, now: datetime, room: float, warm: float) -> bool:
        """The heating helps the airco only if the airco alone does not make it: more than 1 degree too cold and less
        than 0.3 degree warmer in the last 30 minutes, or more than 3 degrees too cold."""
        if room >= warm - 1:
            self.ac_since = []
            return False
        self.ac_since = [(t, r) for t, r in self.ac_since if now - t <= timedelta(minutes=35)] + [(now, room)]
        if room < warm - 3:
            return True
        old = [r for t, r in self.ac_since if now - t >= timedelta(minutes=30)]
        return bool(old) and room - old[0] < 0.3

    def _ac_heat(self, room: float, warm: float, rest: bool) -> tuple:
        """("heat", setpoint, fan) or ("off", None): off once the room is warm (the target), on again below the
        target - 0.5; while it is cold pushed (a higher setpoint, more fan)."""
        if room >= warm or (rest and room > warm - AC_BACK):
            self.rest = True
            return "off", None
        self.rest = False
        t = int(round(warm))
        return "heat", min(AC_HEAT_MAX, t + (AC_PUSH if room < warm - 0.3 else 0)), FAN_HARD if room < warm - 1 else FAN_SOFT

    async def _apply(self, s: dict, ac: tuple, cv: float) -> None:
        call = self.hass.services.async_call
        if s["cv"] and cv != self.sent_cv:
            self.sent_cv = cv
            await call("climate", "set_temperature", {"entity_id": s["cv"], "temperature": cv, "hvac_mode": "heat"}, blocking=False)
        if s["airco"] and ac != self.sent_ac:
            _LOGGER.info("NOIR smart: airco %s (was %s)", ac, self.sent_ac)
            self.sent_ac = ac
            if ac[0] == "off":
                await call("climate", "set_hvac_mode", {"entity_id": s["airco"], "hvac_mode": "off"}, blocking=False)
            else:
                # Every infrared frame carries the whole state. The fan first (while it may still be off), then on with
                # the temperature, one after the other: two frames at once made the airco miss "on" (it stayed off).
                st = self.hass.states.get(s["airco"])
                if len(ac) > 2 and st and ac[2] in (st.attributes.get("fan_modes") or []) and st.attributes.get("fan_mode") != ac[2]:
                    await call("climate", "set_fan_mode", {"entity_id": s["airco"], "fan_mode": ac[2]}, blocking=True)
                    await asyncio.sleep(1.5)
                await call("climate", "set_temperature", {"entity_id": s["airco"], "temperature": ac[1], "hvac_mode": ac[0]},
                           blocking=True)
