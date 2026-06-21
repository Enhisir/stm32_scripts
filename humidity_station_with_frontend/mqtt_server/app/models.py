from dataclasses import dataclass, asdict
from typing import Any, Literal, Optional

from pydantic import BaseModel


@dataclass
class TelemetryPoint:
    ts: str
    value: float


@dataclass
class LogEntry:
    ts: str
    level: str
    source: str
    message: str


class ControlRequest(BaseModel):
    command: Literal["on", "off", "auto"]


class StateSnapshot(BaseModel):
    mqtt_connected: bool
    soil_humidity: Optional[float] = None
    temperature: Optional[float] = None
    light: Optional[float] = None
    water_present: Optional[bool] = None
    pump_state: Optional[str] = None
    lamp_state: Optional[str] = None
    system_status: Optional[dict[str, Any]] = None
    pump_auto: bool
    lamp_auto: bool


def dataclass_to_dict(value: Any) -> dict[str, Any]:
    return asdict(value)