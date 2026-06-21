from __future__ import annotations

import json

import paho.mqtt.client as mqtt

from app.config import settings
from app.logic import logic
from app.storage import state


def payload_text(msg: mqtt.MQTTMessage) -> str:
    return msg.payload.decode("utf-8", errors="replace").strip()


def parse_bool_payload(value: str) -> bool:
    normalized = value.strip().lower()
    if normalized in {"1", "true", "on", "yes"}:
        return True
    if normalized in {"0", "false", "off", "no"}:
        return False
    raise ValueError(f"Cannot parse boolean value: {value}")


class MqttService:
    def __init__(self) -> None:
        self.client = mqtt.Client(client_id=settings.mqtt.client_id)
        self.client.on_connect = self.on_connect
        self.client.on_disconnect = self.on_disconnect
        self.client.on_message = self.on_message

    def start(self) -> None:
        self.client.connect(settings.mqtt.broker, settings.mqtt.port, 60)
        self.client.loop_start()
        state.add_log("info", "system", "mqtt_loop_started")

    def stop(self) -> None:
        self.client.loop_stop()
        self.client.disconnect()
        state.add_log("info", "system", "mqtt_loop_stopped")

    def publish(self, topic: str, payload: str) -> None:
        self.client.publish(topic, payload, qos=1, retain=False)

    def subscribe_all(self) -> None:
        self.client.subscribe(settings.mqtt.topic_soil_humidity)
        self.client.subscribe(settings.mqtt.topic_temperature)
        self.client.subscribe(settings.mqtt.topic_light)
        self.client.subscribe(settings.mqtt.topic_water)
        self.client.subscribe(settings.mqtt.topic_pump_state)
        self.client.subscribe(settings.mqtt.topic_lamp_state)
        self.client.subscribe(settings.mqtt.topic_system_status)
        self.client.subscribe(settings.mqtt.topic_system_log)

    def on_connect(self, client: mqtt.Client, userdata, flags, rc: int) -> None:
        state.set_mqtt_connected(rc == 0)

        if rc != 0:
            state.add_log("error", "mqtt", f"connect_failed:{rc}")
            return

        state.add_log("info", "mqtt", f"connected:{rc}")
        self.subscribe_all()
        state.add_log("info", "mqtt", "subscriptions_ready")
        logic.evaluate()

    def on_disconnect(self, client: mqtt.Client, userdata, rc: int) -> None:
        state.set_mqtt_connected(False)
        state.add_log("warning", "mqtt", f"disconnected:{rc}")

    def on_message(self, client: mqtt.Client, userdata, msg: mqtt.MQTTMessage) -> None:
        topic = msg.topic
        text = payload_text(msg)

        try:
            if topic == settings.mqtt.topic_soil_humidity:
                humidity = float(text)
                state.add_point("soil_humidity", humidity)
                state.add_log("debug", "mqtt", f"soil_humidity:{humidity}")
                logic.evaluate()

            elif topic == settings.mqtt.topic_temperature:
                temperature = float(text)
                state.add_point("temperature", temperature)

            elif topic == settings.mqtt.topic_light:
                light = float(text)
                state.add_point("light", light)
                state.add_log("debug", "mqtt", f"light:{light}")
                logic.evaluate()

            elif topic == settings.mqtt.topic_water:
                water_present = parse_bool_payload(text)
                state.set_latest("water_present", water_present)
                state.add_log("info", "mqtt", f"water_present:{water_present}")
                logic.evaluate()

            elif topic == settings.mqtt.topic_pump_state:
                state.set_latest("pump_state", text)
                state.add_log("info", "mqtt", f"pump_state:{text}")
                logic.evaluate()

            elif topic == settings.mqtt.topic_lamp_state:
                state.set_latest("lamp_state", text)
                state.add_log("info", "mqtt", f"lamp_state:{text}")
                logic.evaluate()

            elif topic == settings.mqtt.topic_system_status:
                try:
                    parsed = json.loads(text)
                except json.JSONDecodeError:
                    parsed = {"raw": text}
                state.set_latest("system_status", parsed)

            elif topic == settings.mqtt.topic_system_log:
                state.add_log("info", "device", text)

            else:
                state.add_log("warning", "mqtt", f"unknown_topic:{topic}:{text}")

        except Exception as exc:
            state.add_log("error", "mqtt", f"message_error:{topic}:{exc}")


mqtt_service = MqttService()
logic.bind_mqtt(mqtt_service)