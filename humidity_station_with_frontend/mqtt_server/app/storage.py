from __future__ import annotations

from collections import deque
from dataclasses import asdict
from datetime import datetime, timezone
from threading import RLock
from typing import Any

from app.models import LogEntry, TelemetryPoint
from app.config import settings
from app.csv_loader import csv_logger


def utc_now_iso() -> str:
    return datetime.now(timezone.utc).isoformat()


class AppState:
    def __init__(self) -> None:
        self.lock = RLock()

        self.mqtt_connected: bool = False
        self.pump_auto: bool = True
        self.lamp_auto: bool = True

        self.latest: dict[str, Any] = {
            "soil_humidity": None,
            "temperature": None,
            "light": None,
            "water_present": None,
            "pump_state": None,
            "lamp_state": None,
            "system_status": None,
        }

        self.telemetry: dict[str, deque[TelemetryPoint]] = {
            "soil_humidity": deque(maxlen=settings.storage.max_telemetry_points),
            "temperature": deque(maxlen=settings.storage.max_telemetry_points),
            "light": deque(maxlen=settings.storage.max_telemetry_points),
        }

        self.logs: deque[LogEntry] = deque(maxlen=settings.storage.max_log_entries)

    def add_log(self, level: str, source: str, message: str) -> None:
        ts = utc_now_iso()
        entry = LogEntry(
            ts=ts,
            level=level,
            source=source,
            message=message,
        )

        with self.lock:
            self.logs.append(entry)

        csv_logger.write(
            ts=entry.ts,
            level=entry.level,
            source=entry.source,
            message=entry.message,
        )

    def set_latest(self, key: str, value: Any) -> None:
        with self.lock:
            self.latest[key] = value

    def add_point(self, metric: str, value: float) -> None:
        with self.lock:
            self.latest[metric] = value
            self.telemetry[metric].append(
                TelemetryPoint(ts=utc_now_iso(), value=value)
            )

    def set_mqtt_connected(self, connected: bool) -> None:
        with self.lock:
            self.mqtt_connected = connected

    def set_automation(self, *, pump_auto: bool | None = None, lamp_auto: bool | None = None) -> None:
        with self.lock:
            if pump_auto is not None:
                self.pump_auto = pump_auto
            if lamp_auto is not None:
                self.lamp_auto = lamp_auto

    def snapshot(self) -> dict[str, Any]:
        with self.lock:
            return {
                "mqtt_connected": self.mqtt_connected,
                **self.latest,
                "pump_auto": self.pump_auto,
                "lamp_auto": self.lamp_auto,
            }

    def get_logs(self, limit: int) -> list[dict[str, Any]]:
        with self.lock:
            items = list(self.logs)[-limit:]
        return [asdict(item) for item in items]

    def get_series(self, metric: str, limit: int) -> list[dict[str, Any]]:
        with self.lock:
            points = list(self.telemetry[metric])[-limit:]
        return [asdict(point) for point in points]


state = AppState()