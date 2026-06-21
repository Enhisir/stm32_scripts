from __future__ import annotations

from threading import RLock

from app.config import settings
from app.storage import state


class LogicController:
    def __init__(self) -> None:
        self.lock = RLock()
        self.mqtt_service = None

    def bind_mqtt(self, mqtt_service: "MqttService") -> None:
        self.mqtt_service = mqtt_service

    def set_pump_auto(self, enabled: bool) -> None:
        state.set_automation(pump_auto=enabled)
        state.add_log("info", "logic", f"pump_auto={'on' if enabled else 'off'}")

    def set_lamp_auto(self, enabled: bool) -> None:
        state.set_automation(lamp_auto=enabled)
        state.add_log("info", "logic", f"lamp_auto={'on' if enabled else 'off'}")

    def publish_pump(self, command: str) -> None:
        if not self.mqtt_service:
            return
        self.mqtt_service.publish(settings.mqtt.topic_pump_cmd, command)
        state.add_log("info", "logic", f"pump_cmd:{command}")

    def publish_lamp(self, command: str) -> None:
        if not self.mqtt_service:
            return
        self.mqtt_service.publish(settings.mqtt.topic_lamp_cmd, command)
        state.add_log("info", "logic", f"lamp_cmd:{command}")

    def evaluate(self) -> None:
        with self.lock:
            snapshot = state.snapshot()

            soil_humidity = snapshot["soil_humidity"]
            light = snapshot["light"]
            water_present = snapshot["water_present"]
            pump_state = snapshot["pump_state"]
            lamp_state = snapshot["lamp_state"]
            pump_auto = snapshot["pump_auto"]
            lamp_auto = snapshot["lamp_auto"]

            if pump_auto:
                if water_present is False and pump_state == "on":
                    self.publish_pump("off")
                elif (
                    water_present is True
                    and soil_humidity is not None
                    and pump_state != "on"
                    and soil_humidity <= settings.logic.soil_dry_threshold
                ):
                    self.publish_pump("on")

            if lamp_auto and light is not None:
                if lamp_state != "on" and light <= settings.logic.light_dark_threshold:
                    self.publish_lamp("on")
                elif lamp_state == "on" and light >= settings.logic.light_bright_threshold:
                    self.publish_lamp("off")


logic = LogicController()