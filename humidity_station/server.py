import paho.mqtt.client as mqtt
from config_loader import load_config

config = load_config("config.json")

MQTT_BROKER = config["mqtt"]["broker"]
MQTT_PORT = config["mqtt"]["port"]
TOPIC_HUMIDITY = config["mqtt"]["topic_humidity"]
TOPIC_PUMP = config["mqtt"]["topic_pump"]

CRITICAL_HUMIDITY = config["logic"]["critical_humidity"]

pump_busy = False

msg_playload = lambda msg: msg.payload.decode().strip()

def on_connect(client, userdata, flags, rc):
    print(f"Connected: {rc}")
    client.subscribe(TOPIC_HUMIDITY)
    client.subscribe(TOPIC_PUMP)
    client.publish(TOPIC_PUMP, "stop", qos=2, retain=True)


def on_humidity(msg, client):
    global pump_busy

    try:
        h = float(msg_playload(msg))
        print(f"Humidity: {h}")

        if not pump_busy and h >= CRITICAL_HUMIDITY:  # исправить в реальной задаче
            print("Too low! Sending watering... (to be real, it's reverse situation)")
            client.publish(TOPIC_PUMP, "watering", qos=2, retain=True)
            pump_busy = True
    except ValueError:
        print(f"Error: invalid humidity '{msg.payload}'")


def on_pump(msg, client):
    global pump_busy

    cmd = msg.payload.decode().strip()
    if cmd == "stop":
        print("Watering stopped.")
        pump_busy = False


def on_message(client, userdata, msg):
    global pump_busy

    topic = msg.topic
    try:
        if topic == TOPIC_HUMIDITY:
            on_humidity(msg, client)
        elif topic == TOPIC_PUMP:
            on_pump(msg, client)
        else:
            print(f"Unknown message [topic {topic}]: {msg_playload(msg)}")
    except Exception as e:
        print(f"Error: failed to process MQTT message:", e, sep="\n")


client = mqtt.Client()
client.on_connect = on_connect
client.on_message = on_message

client.connect(MQTT_BROKER, MQTT_PORT, 60)
client.loop_forever()
