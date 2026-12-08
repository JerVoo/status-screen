"""Current weather and the lunch-time rain forecast from Open-Meteo (no account or key needed)."""

from __future__ import annotations

import http.client
import json
import logging
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from collections.abc import Callable

from .store import Store

log = logging.getLogger("bliep.weather")

API_URL = "https://api.open-meteo.com/v1/forecast"
POLL_SECONDS = 15 * 60
RETRY_SECONDS = 2 * 60
TIMEOUT = 15
# Upper limits in km/h of Beaufort 0..11; anything above is 12.
BEAUFORT_KMH = [1, 6, 12, 20, 29, 39, 50, 62, 75, 89, 103, 118]


def fetch(lat: float, lon: float, tz: str) -> dict:
    query = urllib.parse.urlencode({
        "latitude": lat,
        "longitude": lon,
        "current": "temperature_2m,weather_code,is_day,wind_speed_10m",
        "hourly": "temperature_2m,weather_code,precipitation_probability,is_day",
        "daily": "temperature_2m_min,temperature_2m_max,precipitation_probability_max,sunrise,sunset",
        "minutely_15": "precipitation",
        "forecast_days": 2,  # the hourly strip runs past midnight in the evening
        "timezone": tz,
        "timeformat": "unixtime",
    })
    with urllib.request.urlopen(f"{API_URL}?{query}", timeout=TIMEOUT) as response:
        return json.loads(response.read())


def beaufort(kmh: float) -> int:
    return next((bft for bft, limit in enumerate(BEAUFORT_KMH) if kmh < limit), 12)


def _first(values: object) -> float | None:
    if isinstance(values, list) and values and values[0] is not None:
        return float(values[0])
    return None


def _hours(hourly: dict) -> list[list]:
    """[[time, weather code, is_day, temp, rain chance], ...]; hours with missing values are skipped."""
    rows = zip(hourly.get("time", []), hourly.get("weather_code", []), hourly.get("is_day", []),
               hourly.get("temperature_2m", []), hourly.get("precipitation_probability", []))
    return [[int(t), int(code), bool(day), round(float(temp)), None if pct is None else round(float(pct))]
            for t, code, day, temp, pct in rows if None not in (t, code, day, temp)]


def parse(data: dict, now: float) -> dict:
    current = data["current"]
    daily = data.get("daily") or {}
    low, high, chance = (_first(daily.get(k)) for k in
                         ("temperature_2m_min", "temperature_2m_max", "precipitation_probability_max"))
    minutely = data.get("minutely_15") or {}
    slots = [[int(t), float(mm or 0)] for t, mm in zip(minutely.get("time", []), minutely.get("precipitation", []))]
    return {
        "ok": True,
        "error": "",
        "temp": round(float(current["temperature_2m"])),
        "code": int(current["weather_code"]),
        "is_day": bool(current.get("is_day", 1)),
        "min": None if low is None else round(low),
        "max": None if high is None else round(high),
        "precip_pct": None if chance is None else round(chance),
        "wind_bft": beaufort(float(current.get("wind_speed_10m") or 0)),
        "rain": slots,
        "hours": _hours(data.get("hourly") or {}),
        "sunrise": _first(daily.get("sunrise")),
        "sunset": _first(daily.get("sunset")),
        "updated": now,
    }


class Poller:
    def __init__(self, store: Store, get_config: Callable[[], dict]) -> None:
        self.store = store
        self.get_config = get_config
        self.wakeup = threading.Event()

    def run(self, stop: threading.Event) -> None:
        while not stop.is_set():
            ok = self.poll_once()
            self.wakeup.wait(POLL_SECONDS if ok else RETRY_SECONDS)
            self.wakeup.clear()

    def poll_once(self) -> bool:
        cfg = self.get_config()
        weather = cfg["weather"]
        if not weather.get("enabled", True):
            self._store({})
            return True
        try:
            data = fetch(weather["lat"], weather["lon"], cfg["work"]["tz"])
            fresh = parse(data, time.time())
        except (urllib.error.URLError, OSError, http.client.HTTPException, ValueError, KeyError, TypeError) as exc:
            log.warning("Weer ophalen mislukt: %s", exc)
            with self.store.lock:
                self.store.data["weather"] = {**self.store.data["weather"], "ok": False, "error": str(exc)}
            return False
        self._store(fresh)
        return True

    def _store(self, fresh: dict) -> None:
        with self.store.lock:
            before = self.store.data["weather"]
            keys = ("temp", "code", "is_day", "rain", "min", "max", "precip_pct", "wind_bft", "hours", "sunrise", "sunset")
            changed = {k: before.get(k) for k in keys} != {k: fresh.get(k) for k in keys}
            self.store.data["weather"] = fresh
        if changed:
            self.store.changed(significant=False)
