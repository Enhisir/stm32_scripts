import json
import os
from dataclasses import dataclass
from typing import Any


@dataclass
class MqttSettings:
    broker: str
    port: int
    client_id: str

    topic_soil_humidity: str
    topic_temperature: str
    topic_light: str
    topic_water: str

    topic_pump_cmd: str
    topic_pump_state: str

    topic_lamp_cmd: str
    topic_lamp_state: str

    topic_system_status: str
    topic_system_log: str


@dataclass
class LogicSettings:
    soil_dry_threshold: float
    light_dark_threshold: float
    light_bright_threshold: float


@dataclass
class StorageSettings:
    max_telemetry_points: int
    max_log_entries: int


@dataclass
class HttpSettings:
    host: str
    port: int
    cors_origins: list[str]


@dataclass
class LoggingSettings:
    csv_enabled: bool
    csv_path: str


@dataclass
class Settings:
    mqtt: MqttSettings
    logic: LogicSettings
    storage: StorageSettings
    http: HttpSettings
    logging: LoggingSettings


def load_config(path: str) -> dict[str, Any]:
    if not os.path.exists(path):
        raise FileNotFoundError(f"Config file not found: {path}")

    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def build_settings(path: str = "config.json") -> Settings:
    raw = load_config(path)

    return Settings(
        mqtt=MqttSettings(**raw["mqtt"]),
        logic=LogicSettings(**raw["logic"]),
        storage=StorageSettings(**raw["storage"]),
        http=HttpSettings(**raw["http"]),
        logging=LoggingSettings(**raw["logging"]),
    )


settings = build_settings()