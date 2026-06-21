#!/usr/bin/env python3
"""
STM32 stub simulator for the smart gardener system.

Features:
- Publishes telemetry:
  - /class/stand4/telemetry/humidity
  - /class/stand4/telemetry/temperature
  - /class/stand4/telemetry/light
  - /class/stand4/telemetry/water
- Reacts to commands:
  - /class/stand4/pump/cmd: on | off
  - /class/stand4/lamp/cmd: on | off
- Publishes states:
  - /class/stand4/pump/state
  - /class/stand4/lamp/state
  - /class/stand4/system/status
  - /class/stand4/system/log

Usage:
    pip install paho-mqtt
    python stm32_stub.py
    python stm32_stub.py --config config.json

Interactive console commands while running:
    water on
    water off
    light 0.28
    humidity 62
    temp 24.5
    status
    help
    quit
"""

from __future__ import annotations

import argparse
import json
import math
import random
import signal
import sys
import threading
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import paho.mqtt.client as mqtt


DEFAULT_CONFIG = {
    "mqtt": {
        "broker": "127.0.0.1",
        "port": 1883,
        "client_id": "stand4-stub",
        "topic_soil_humidity": "/class/stand4/telemetry/humidity",
        "topic_temperature": "/class/stand4/telemetry/temperature",
        "topic_light": "/class/stand4/telemetry/light",
        "topic_water": "/class/stand4/telemetry/water",
        "topic_pump_cmd": "/class/stand4/pump/cmd",
        "topic_pump_state": "/class/stand4/pump/state",
        "topic_lamp_cmd": "/class/stand4/lamp/cmd",
        "topic_lamp_state": "/class/stand4/lamp/state",
        "topic_system_status": "/class/stand4/system/status",
        "topic_system_log": "/class/stand4/system/log"
    },
    "device": {
        "publish_interval_sec": 2.0,
        "pump_work_time_sec": 3.0,
        "humidity_evaporation_per_tick": 0.8,
        "humidity_pump_boost_per_tick": 7.0,
        "temperature_base": 24.0,
        "temperature_noise": 0.4,
        "humidity_start": 56.0,
        "light_start": 0.40,
        "water_present": True,
        "pump_on": False,
        "lamp_on": False
    }
}


def deep_merge(base: dict[str, Any], extra: dict[str, Any]) -> dict[str, Any]:
    result = dict(base)
    for key, value in extra.items():
        if isinstance(value, dict) and isinstance(result.get(key), dict):
            result[key] = deep_merge(result[key], value)
        else:
            result[key] = value
    return result


def load_config(path: str | None) -> dict[str, Any]:
    config = DEFAULT_CONFIG
    if not path:
        return config
    file_path = Path(path)
    if not file_path.exists():
        raise FileNotFoundError(f"Config file not found: {file_path}")
    raw = json.loads(file_path.read_text(encoding="utf-8"))
    return deep_merge(config, raw)


@dataclass
class Topics:
    soil_humidity: str
    temperature: str
    light: str
    water: str
    pump_cmd: str
    pump_state: str
    lamp_cmd: str
    lamp_state: str
    system_status: str
    system_log: str


class DeviceStub:
    def __init__(self, cfg: dict[str, Any]) -> None:
        mqtt_cfg = cfg["mqtt"]
        dev_cfg = cfg["device"]

        self.topics = Topics(
            soil_humidity=mqtt_cfg["topic_soil_humidity"],
            temperature=mqtt_cfg["topic_temperature"],
            light=mqtt_cfg["topic_light"],
            water=mqtt_cfg["topic_water"],
            pump_cmd=mqtt_cfg["topic_pump_cmd"],
            pump_state=mqtt_cfg["topic_pump_state"],
            lamp_cmd=mqtt_cfg["topic_lamp_cmd"],
            lamp_state=mqtt_cfg["topic_lamp_state"],
            system_status=mqtt_cfg["topic_system_status"],
            system_log=mqtt_cfg["topic_system_log"],
        )

        self.publish_interval_sec = float(dev_cfg["publish_interval_sec"])
        self.pump_work_time_sec = float(dev_cfg["pump_work_time_sec"])
        self.humidity_evaporation_per_tick = float(dev_cfg["humidity_evaporation_per_tick"])
        self.humidity_pump_boost_per_tick = float(dev_cfg["humidity_pump_boost_per_tick"])
        self.temperature_base = float(dev_cfg["temperature_base"])
        self.temperature_noise = float(dev_cfg["temperature_noise"])

        self.lock = threading.RLock()
        self.stop_event = threading.Event()
        self.pump_timer: threading.Timer | None = None
        self.start_time = time.time()
        self.last_temperature = self.temperature_base

        self.soil_humidity = float(dev_cfg["humidity_start"])
        self.light_level = float(dev_cfg["light_start"])
        self.water_present = bool(dev_cfg["water_present"])
        self.pump_on = bool(dev_cfg["pump_on"])
        self.lamp_on = bool(dev_cfg["lamp_on"])
        self.mqtt_connected = False

        self.client = mqtt.Client(client_id=mqtt_cfg["client_id"], clean_session=True)
        self.client.on_connect = self.on_connect
        self.client.on_disconnect = self.on_disconnect
        self.client.on_message = self.on_message

        self.broker = mqtt_cfg["broker"]
        self.port = int(mqtt_cfg["port"])

    # ---------- MQTT helpers ----------

    def publish(self, topic: str, payload: str, *, retain: bool = False, qos: int = 1) -> None:
        self.client.publish(topic, payload, qos=qos, retain=retain)

    def publish_log(self, message: str) -> None:
        print(f"[LOG] {message}")
        self.publish(self.topics.system_log, message, retain=False, qos=1)

    def publish_status(self) -> None:
        with self.lock:
            payload = json.dumps(
                {
                    "mqtt": self.mqtt_connected,
                    "pump": self.pump_on,
                    "lamp": self.lamp_on,
                    "water": self.water_present,
                },
                separators=(",", ":"),
            )
        self.publish(self.topics.system_status, payload, retain=False, qos=1)

    def publish_retained_state(self) -> None:
        with self.lock:
            pump = "on" if self.pump_on else "off"
            lamp = "on" if self.lamp_on else "off"
            water = "1" if self.water_present else "0"

        self.publish(self.topics.pump_state, pump, retain=True, qos=1)
        self.publish(self.topics.lamp_state, lamp, retain=True, qos=1)
        self.publish(self.topics.water, water, retain=True, qos=1)
        self.publish_status()

    def publish_telemetry(self) -> None:
        with self.lock:
            humidity = self.soil_humidity
            temperature = self.last_temperature
            light = self.light_level

        self.publish(self.topics.soil_humidity, f"{humidity:.2f}", retain=False, qos=1)
        self.publish(self.topics.temperature, f"{temperature:.2f}", retain=False, qos=1)
        self.publish(self.topics.light, f"{light:.3f}", retain=False, qos=1)
        self.publish(self.topics.water, "1" if self.water_present else "0", retain=True, qos=1)
        self.publish_status()

        print(
            f"[DATA] humidity={humidity:.2f} temp={temperature:.2f} "
            f"light={light:.3f} water={int(self.water_present)} "
            f"pump={int(self.pump_on)} lamp={int(self.lamp_on)}"
        )

    # ---------- Device behavior ----------

    def schedule_pump_timeout(self) -> None:
        if self.pump_timer:
            self.pump_timer.cancel()
        self.pump_timer = threading.Timer(self.pump_work_time_sec, self._pump_timeout)
        self.pump_timer.daemon = True
        self.pump_timer.start()

    def _pump_timeout(self) -> None:
        with self.lock:
            if not self.pump_on:
                return
            self.pump_on = False

        self.publish(self.topics.pump_state, "off", retain=True, qos=1)
        self.publish_status()
        self.publish_log("pump:off_timeout")

    def set_pump(self, on: bool, reason: str) -> None:
        with self.lock:
            if on and not self.water_present:
                self.publish(self.topics.pump_state, "blocked_no_water", retain=True, qos=1)
                self.publish_status()
                self.publish_log("pump:on_blocked_no_water")
                return

            if self.pump_on == on:
                return

            self.pump_on = on

        if on:
            self.publish(self.topics.pump_state, "on", retain=True, qos=1)
            self.publish_status()
            self.publish_log(f"pump:on:{reason}")
            self.schedule_pump_timeout()
        else:
            if self.pump_timer:
                self.pump_timer.cancel()
                self.pump_timer = None
            self.publish(self.topics.pump_state, "off", retain=True, qos=1)
            self.publish_status()
            self.publish_log(f"pump:off:{reason}")

    def set_lamp(self, on: bool, reason: str) -> None:
        with self.lock:
            if self.lamp_on == on:
                return
            self.lamp_on = on

        self.publish(self.topics.lamp_state, "on" if on else "off", retain=True, qos=1)
        self.publish_status()
        self.publish_log(f"lamp:{'on' if on else 'off'}:{reason}")

    def set_water(self, present: bool, reason: str) -> None:
        need_turn_off = False
        with self.lock:
            if self.water_present == present:
                return
            self.water_present = present
            if not present and self.pump_on:
                need_turn_off = True

        self.publish(self.topics.water, "1" if present else "0", retain=True, qos=1)
        self.publish_status()
        self.publish_log(f"water:{'present' if present else 'empty'}:{reason}")

        if need_turn_off:
            self.set_pump(False, "water_empty")

    def telemetry_tick(self) -> None:
        elapsed = time.time() - self.start_time

        with self.lock:
            self.soil_humidity -= self.humidity_evaporation_per_tick
            if self.pump_on and self.water_present:
                self.soil_humidity += self.humidity_pump_boost_per_tick

            self.soil_humidity = max(0.0, min(100.0, self.soil_humidity))

            temp_wave = math.sin(elapsed / 30.0) * 0.8
            self.last_temperature = self.temperature_base + temp_wave + random.uniform(
                -self.temperature_noise, self.temperature_noise
            )

            if not self.lamp_on:
                self.light_level += random.uniform(-0.03, 0.03)
            else:
                self.light_level += random.uniform(0.02, 0.06)

            self.light_level = max(0.0, min(1.0, self.light_level))

        self.publish_telemetry()

    # ---------- MQTT callbacks ----------

    def on_connect(self, client: mqtt.Client, userdata, flags, rc: int) -> None:
        self.mqtt_connected = (rc == 0)
        print(f"[MQTT] Connected: {rc}")
        if rc != 0:
            return

        client.subscribe(self.topics.pump_cmd, qos=1)
        client.subscribe(self.topics.lamp_cmd, qos=1)

        self.publish_retained_state()
        self.publish_log("system:mqtt_connected")
        self.publish_telemetry()

    def on_disconnect(self, client: mqtt.Client, userdata, rc: int) -> None:
        self.mqtt_connected = False
        print(f"[MQTT] Disconnected: {rc}")

    def on_message(self, client: mqtt.Client, userdata, msg: mqtt.MQTTMessage) -> None:
        topic = msg.topic
        payload = msg.payload.decode("utf-8", errors="replace").strip()
        print(f"[MQTT] {topic} -> {payload}")

        if topic == self.topics.pump_cmd:
            if payload == "on":
                self.set_pump(True, "mqtt")
            elif payload == "off":
                self.set_pump(False, "mqtt")
            else:
                self.publish_log(f"pump:unknown_cmd:{payload}")

        elif topic == self.topics.lamp_cmd:
            if payload == "on":
                self.set_lamp(True, "mqtt")
            elif payload == "off":
                self.set_lamp(False, "mqtt")
            else:
                self.publish_log(f"lamp:unknown_cmd:{payload}")

    # ---------- Runtime ----------

    def telemetry_loop(self) -> None:
        while not self.stop_event.is_set():
            try:
                self.telemetry_tick()
            except Exception as exc:
                self.publish_log(f"telemetry:error:{exc}")
            self.stop_event.wait(self.publish_interval_sec)

    def console_loop(self) -> None:
        help_text = (
            "Commands:\n"
            "  water on|off\n"
            "  light <0..1>\n"
            "  humidity <0..100>\n"
            "  temp <number>\n"
            "  pump on|off\n"
            "  lamp on|off\n"
            "  status\n"
            "  help\n"
            "  quit\n"
        )
        print(help_text, flush=True)

        while not self.stop_event.is_set():
            try:
                raw = input("> ").strip()
            except EOFError:
                self.stop_event.set()
                break

            if not raw:
                continue

            parts = raw.split()
            cmd = parts[0].lower()

            try:
                if cmd == "quit":
                    self.stop_event.set()
                    break

                if cmd == "help":
                    print(help_text, flush=True)
                    continue

                if cmd == "status":
                    with self.lock:
                        print(
                            {
                                "soil_humidity": round(self.soil_humidity, 2),
                                "temperature": round(self.last_temperature, 2),
                                "light": round(self.light_level, 3),
                                "water_present": self.water_present,
                                "pump_on": self.pump_on,
                                "lamp_on": self.lamp_on,
                            },
                            flush=True,
                        )
                    continue

                if cmd == "water" and len(parts) == 2:
                    self.set_water(parts[1].lower() == "on", "console")
                    continue

                if cmd == "light" and len(parts) == 2:
                    value = max(0.0, min(1.0, float(parts[1])))
                    with self.lock:
                        self.light_level = value
                    self.publish_telemetry()
                    continue

                if cmd == "humidity" and len(parts) == 2:
                    value = max(0.0, min(100.0, float(parts[1])))
                    with self.lock:
                        self.soil_humidity = value
                    self.publish_telemetry()
                    continue

                if cmd == "temp" and len(parts) == 2:
                    value = float(parts[1])
                    with self.lock:
                        self.last_temperature = value
                    self.publish_telemetry()
                    continue

                if cmd == "pump" and len(parts) == 2:
                    self.set_pump(parts[1].lower() == "on", "console")
                    continue

                if cmd == "lamp" and len(parts) == 2:
                    self.set_lamp(parts[1].lower() == "on", "console")
                    continue

                print("Unknown command. Type 'help'.", flush=True)
            except Exception as exc:
                print(f"Command error: {exc}", flush=True)

    def run(self) -> None:
        def handle_signal(signum, frame) -> None:
            self.stop_event.set()

        signal.signal(signal.SIGINT, handle_signal)
        signal.signal(signal.SIGTERM, handle_signal)

        self.client.connect(self.broker, self.port, 60)
        self.client.loop_start()

        telemetry_thread = threading.Thread(target=self.telemetry_loop, daemon=True)
        telemetry_thread.start()

        try:
            self.console_loop()
        finally:
            self.stop_event.set()
            if self.pump_timer:
                self.pump_timer.cancel()
            self.client.loop_stop()
            self.client.disconnect()
            print("Stub stopped.")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", default=None, help="Path to config JSON")
    args = parser.parse_args()

    cfg = load_config(args.config)
    stub = DeviceStub(cfg)
    stub.run()


if __name__ == "__main__":
    main()
