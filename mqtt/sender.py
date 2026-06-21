import paho.mqtt.client as mqtt
import time
import sys

BROKER = "localhost"
PORT = 1883
TOPIC = "Mytopic"


def on_connect(client, userdata, flags, rc):
    if rc == 0:
        print(f"Успешно подключено к брокеру {BROKER}")
    else:
        print(f"Ошибка подключения. Код: {rc}")


def on_publish(client, userdata, mid):
    print(f"Сообщение опубликовано (ID: {mid})")

client = mqtt.Client()

client.on_connect = on_connect
client.on_publish = on_publish

try:
    client.connect(BROKER, PORT, 60)
    print("Подключаемся к MQTT брокеру...")
except Exception as e:
    print(f"Ошибка подключения: {e}")
    sys.exit(1)

client.loop_start()

print("=" * 50)
print("Simon Says Message Sender")
print("=" * 50)

try:
    while True:
        message = input("Ваше сообщение: ").strip()
        if message:
            formatted_message = f"Simon says: {message}"
            result = client.publish(
                topic=TOPIC,
                payload=formatted_message,
                qos=2,
                retain=False
            )
            if result.rc == mqtt.MQTT_ERR_SUCCESS:
                print(f"Отправлено: {formatted_message}")
            else:
                print(f"Ошибка отправки: {result.rc}")
        time.sleep(0.1)
        
except KeyboardInterrupt:
    print("\nЗавершение работы...")
finally:
    client.loop_stop()
    client.disconnect()
    print("Программа завершена.")