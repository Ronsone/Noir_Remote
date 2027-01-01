"""NOIR Airco through the NOIR Dock: a climate entity per infrared airco (NOIR Builder > Airco, control "ir:mhi").

Home Assistant builds the airco's infrared frame itself (the same Mitsubishi Heavy profile as the remote,
firmware/core/noir-ui.h namespace mhi) and lets the dock send it (ESPHome action <dock>_noir_ir_raw). Infrared gets
no answer back, so the entity remembers what it sent (kept over restarts). Automations - and later smart heating -
drive it like any other climate entity; the remote and the wall panel can pick it as their airco ("climate.…").
"""
from __future__ import annotations

import asyncio
import time

import logging

from homeassistant.components.climate import ClimateEntity, ClimateEntityFeature, HVACMode
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import ATTR_TEMPERATURE, UnitOfTemperature
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.event import async_track_state_change_event
from homeassistant.helpers.restore_state import RestoreEntity

from . import dock as noir_dock
from .const import DOMAIN

_LOGGER = logging.getLogger(__name__)

# the protocol's own mode order: auto, cool, dry, fan, heat
MODES = [HVACMode.AUTO, HVACMode.COOL, HVACMode.DRY, HVACMode.FAN_ONLY, HVACMode.HEAT]
FANS = ["Auto", "1", "2", "3", "4", "HI", "Eco"]
SWINGS = ["Uit", "Op/neer", "Links/rechts", "Alles"]
TMIN, TMAX = 18, 30


# ---- Mitsubishi Heavy (SRK..ZS, remote RLA502A704A): bit for bit as mhi::bits / mhi::timings in noir-ui.h ----
HI, ECO = 9, 6            # fan code of HI POWER and ECONO
HOR, VER = 3, 6           # louvres without swing
HOR_SW, VER_SW = 0, 0     # louvres with swing
START = 3200


def _lsb(v: int, n: int) -> str:
    return "".join("1" if (v >> i) & 1 else "0" for i in range(n))


def _pair(b: str) -> str:
    return "".join("0" if c == "1" else "1" for c in b) + b


def mhi_bits(on: bool, mode: int, temp: int, fan: int, swing: int) -> str:
    b = "0100101001110101110000110101100010100111"
    b += _pair(_lsb(mode, 3) + ("1" if on else "0") + "0000")
    b += _pair(_lsb(max(17, min(31, temp)) - 17, 4) + "0000")
    b += _pair(_lsb(fan if fan <= 4 else HI if fan == 5 else ECO, 4) + "0000")
    hor = HOR_SW if swing & 2 else HOR
    ver = VER_SW if swing & 1 else VER
    panel = _lsb(hor, 4) + _lsb(ver, 4)
    b += _pair("00000" + panel[5:])
    b += _pair(panel)
    b += "11111111000000001111111000000001"
    return b


def mhi_timings(on: bool, mode: int, temp: int, fan: int, swing: int) -> list[int]:
    t = [START, -1600]
    for c in mhi_bits(on, mode, temp, fan, swing):
        t += [400, -1200 if c == "1" else -430]
    t.append(400)
    return t


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry, add: AddEntitiesCallback) -> None:
    nd = hass.data[DOMAIN]
    units = [u for u in nd.model.get("airco", {}).get("units", []) if str(u.get("control", "")) == "ir:mhi"]
    add([DockAirco(hass, entry, i, u.get("name") or "Airco") for i, u in enumerate(units)])


class DockAirco(ClimateEntity, RestoreEntity):
    _attr_has_entity_name = False
    _attr_assumed_state = True   # infrared: no answer from the airco
    _attr_temperature_unit = UnitOfTemperature.CELSIUS
    _attr_target_temperature_step = 1
    _attr_min_temp = TMIN
    _attr_max_temp = TMAX
    _attr_hvac_modes = [HVACMode.OFF, *MODES]
    _attr_fan_modes = FANS
    _attr_swing_modes = SWINGS
    _attr_supported_features = (ClimateEntityFeature.TARGET_TEMPERATURE | ClimateEntityFeature.FAN_MODE
                                | ClimateEntityFeature.SWING_MODE | ClimateEntityFeature.TURN_ON | ClimateEntityFeature.TURN_OFF)

    def __init__(self, hass: HomeAssistant, entry: ConfigEntry, index: int, name: str) -> None:
        self.hass = hass
        self._attr_name = f"NOIR Airco {name}"
        self._attr_unique_id = f"{entry.entry_id}_dock_airco_{index}"
        self._on, self._mode, self._temp, self._fan, self._swing = False, 4, 21, 0, 0
        self._ir_lock, self._ir_at = asyncio.Lock(), 0.0

    def _room(self) -> str:
        """The room temperature: the sensor of smart heating (NOIR Builder > Airco) - infrared reports none."""
        return self.hass.data[DOMAIN].model.get("smart", {}).get("room", "")

    @property
    def current_temperature(self) -> float | None:
        st = self.hass.states.get(self._room()) if self._room() else None
        try:
            return round(float(st.state), 1) if st else None
        except ValueError:
            return None

    async def async_added_to_hass(self) -> None:
        if self._room():
            self.async_on_remove(async_track_state_change_event(
                self.hass, [self._room()], lambda _e: self.async_write_ha_state()))
        last = await self.async_get_last_state()
        if last is None:
            return
        a = last.attributes
        self._on = last.state not in (HVACMode.OFF, "unavailable", "unknown")
        if last.state in MODES:
            self._mode = MODES.index(HVACMode(last.state))
        self._temp = int(max(TMIN, min(TMAX, float(a.get(ATTR_TEMPERATURE) or self._temp))))
        if a.get("fan_mode") in FANS:
            self._fan = FANS.index(a["fan_mode"])
        if a.get("swing_mode") in SWINGS:
            self._swing = SWINGS.index(a["swing_mode"])

    @property
    def available(self) -> bool:
        return bool(noir_dock.find(self.hass))

    @property
    def hvac_mode(self) -> HVACMode:
        return MODES[self._mode] if self._on else HVACMode.OFF

    @property
    def target_temperature(self) -> float:
        return self._temp

    @property
    def fan_mode(self) -> str:
        return FANS[self._fan]

    @property
    def swing_mode(self) -> str:
        return SWINGS[self._swing]

    async def _send(self) -> None:
        async with self._ir_lock:   # one frame at a time, a moment apart: the airco misses a frame sent right after another
            wait = 1.2 - (time.monotonic() - self._ir_at)
            if wait > 0:
                await asyncio.sleep(wait)
            await self._send_now()
            self._ir_at = time.monotonic()

    async def _send_now(self) -> None:
        d = noir_dock.find(self.hass)
        if not d:
            _LOGGER.warning("NOIR Airco: no NOIR Dock found")
            return
        timings = mhi_timings(self._on, self._mode, self._temp, self._fan, self._swing)
        await self.hass.services.async_call("esphome", f"{d['slug']}_noir_ir_raw", {"timings": timings, "carrier": 38000},
                                            blocking=True)
        self.async_write_ha_state()

    async def async_set_hvac_mode(self, hvac_mode: HVACMode) -> None:
        if hvac_mode == HVACMode.OFF:
            self._on = False
        else:
            self._on, self._mode = True, MODES.index(hvac_mode)
        await self._send()

    async def async_set_temperature(self, **kwargs) -> None:
        if (t := kwargs.get(ATTR_TEMPERATURE)) is not None:
            self._temp = int(max(TMIN, min(TMAX, round(float(t)))))
        if (m := kwargs.get("hvac_mode")) is not None:
            await self.async_set_hvac_mode(m)
            return
        await self._send()

    async def async_set_fan_mode(self, fan_mode: str) -> None:
        if fan_mode in FANS:
            self._fan = FANS.index(fan_mode)
            await self._send()

    async def async_set_swing_mode(self, swing_mode: str) -> None:
        if swing_mode in SWINGS:
            self._swing = SWINGS.index(swing_mode)
            await self._send()

    async def async_turn_on(self) -> None:
        self._on = True
        await self._send()

    async def async_turn_off(self) -> None:
        self._on = False
        await self._send()
