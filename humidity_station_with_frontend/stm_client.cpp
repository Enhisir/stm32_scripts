#include "mbed.h"
#include "Sht31.h"
#include "MQTTmbed.h"
#include "MQTTClientMbedOs.h"
#include "rtos.h"
#include "CircularBuffer.h"

#define MBED_CONF_APP_WIFI_SSID       "Keenetic-5063"
#define MBED_CONF_APP_WIFI_PASSWORD   "iwVRU39b"

#define MQTT_HOSTNAME                 "192.168.1.42"
#define MQTT_PORT                     1883
#define MQTT_CLIENT_ID                "stand4-controller"

#define TOPIC_SOIL_HUMIDITY   "/class/stand4/telemetry/humidity"
#define TOPIC_TEMPERATURE     "/class/stand4/telemetry/temperature"
#define TOPIC_LIGHT           "/class/stand4/telemetry/light"
#define TOPIC_WATER           "/class/stand4/telemetry/water"

#define TOPIC_PUMP_CMD        "/class/stand4/pump/cmd"
#define TOPIC_PUMP_STATE      "/class/stand4/pump/state"

#define TOPIC_LAMP_CMD        "/class/stand4/lamp/cmd"
#define TOPIC_LAMP_STATE      "/class/stand4/lamp/state"

#define TOPIC_SYSTEM_STATUS   "/class/stand4/system/status"
#define TOPIC_SYSTEM_LOG      "/class/stand4/system/log"

#define SOIL_DRY_THRESHOLD            50.0f
#define LIGHT_DARK_THRESHOLD          0.35f
#define LIGHT_BRIGHT_THRESHOLD        0.45f

#define SENSOR_READ_PERIOD_MS         1000
#define MQTT_YIELD_PERIOD_MS          100
#define TELEMETRY_PUBLISH_PERIOD_MS   2000
#define PUMP_WORK_TIME_MS             3000
#define BUTTON_DEBOUNCE_MS            300


// датчик влажности почвы + температуры
Sht31 envSensor(I2C_SDA, I2C_SCL);

// Датчик освещенности
AnalogIn lightSensor(A0);

// Кнопка-переключатель состояния воды
InterruptIn waterButton(D9, PullUp);

// Реле
DigitalOut pumpRelay(D10, 0);
DigitalOut lampRelay(D11, 0);

WiFiInterface *wifi = nullptr;
MQTTClient *g_client = nullptr;
TCPSocket *g_socket = nullptr;

Thread sensorThread;
Thread mqttThread;

Mutex stateMutex;
Mutex commandMutex;

Timeout pumpStopTimeout;
Timer waterButtonDebounceTimer;
EventFlags appFlags;


static const uint32_t FLAG_PUMP_TIMEOUT        = 1 << 0;
static const uint32_t FLAG_WATER_STATE_CHANGED = 1 << 1;

enum CommandType {
    CMD_PUMP_ON,
    CMD_PUMP_OFF,
    CMD_PUMP_AUTO,
    CMD_LAMP_ON,
    CMD_LAMP_OFF,
    CMD_LAMP_AUTO
};

CircularBuffer<CommandType, 16> commandQueue;

bool pumpAutoMode = true;
bool lampAutoMode = true;

struct SystemState {
    float temperature;
    float soilHumidity;
    float lightLevel;
    bool waterPresent;
    bool pumpOn;
    bool lampOn;
    bool mqttConnected;
};

SystemState g_state = {
    0.0f,   // temperature
    0.0f,   // soilHumidity
    0.0f,   // lightLevel
    true,   // waterPresent
    false,  // pumpOn
    false,  // lampOn
    false   // mqttConnected
};

bool enqueue_command(CommandType cmd)
{
    ScopedLock<Mutex> lock(commandMutex);

    if (commandQueue.full()) {
        printf("Command queue full\n");
        return false;
    }

    return commandQueue.push(cmd);
}

bool dequeue_command(CommandType &cmd)
{
    ScopedLock<Mutex> lock(commandMutex);

    if (commandQueue.empty()) {
        return false;
    }

    return commandQueue.pop(cmd);
}

SystemState get_state_snapshot()
{
    ScopedLock<Mutex> lock(stateMutex);
    return g_state;
}

bool mqtt_publish_str(const char *topic, const char *payload, MQTT::QoS qos = MQTT::QOS0, bool retained = false)
{
    if (!g_client) {
        return false;
    }

    MQTT::Message message;
    message.qos = qos;
    message.retained = retained;
    message.dup = false;
    message.payload = (void*)payload;
    message.payloadlen = strlen(payload);

    int rc = g_client->publish(topic, message);
    if (rc != 0) {
        printf("Publish error topic=%s rc=%d\n", topic, rc);
        return false;
    }

    return true;
}

bool mqtt_publish_float(const char *topic, float value, int precision = 2)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%.*f", precision, value);
    return mqtt_publish_str(topic, buf);
}

void publish_log(const char *text)
{
    mqtt_publish_str(TOPIC_SYSTEM_LOG, text, MQTT::QOS0, false);
}

void publish_status()
{
    SystemState s = get_state_snapshot();

    char buf[160];
    snprintf(
        buf,
        sizeof(buf),
        "{\"mqtt\":%s,\"pump\":%s,\"lamp\":%s,\"water\":%s,\"pumpAuto\":%s,\"lampAuto\":%s}",
        s.mqttConnected ? "true" : "false",
        s.pumpOn ? "true" : "false",
        s.lampOn ? "true" : "false",
        s.waterPresent ? "true" : "false",
        pumpAutoMode ? "true" : "false",
        lampAutoMode ? "true" : "false"
    );

    mqtt_publish_str(TOPIC_SYSTEM_STATUS, buf, MQTT::QOS0, false);
}

void publish_telemetry()
{
    SystemState s = get_state_snapshot();

    mqtt_publish_float(TOPIC_SOIL_HUMIDITY, s.soilHumidity, 2);
    mqtt_publish_float(TOPIC_TEMPERATURE, s.temperature, 2);
    mqtt_publish_float(TOPIC_LIGHT, s.lightLevel, 3);
    mqtt_publish_str(TOPIC_WATER, s.waterPresent ? "1" : "0", MQTT::QOS1, true);
}

void pump_timeout_callback()
{
    appFlags.set(FLAG_PUMP_TIMEOUT);
}

void pump_on()
{
    {
        ScopedLock<Mutex> lock(stateMutex);

        if (!g_state.waterPresent) {
            printf("Pump ON blocked: no water\n");
            return;
        }

        if (g_state.pumpOn) {
            return;
        }

        pumpRelay = 1;
        g_state.pumpOn = true;
    }

    printf("Pump ON\n");
    mqtt_publish_str(TOPIC_PUMP_STATE, "on", MQTT::QOS1, true);
    publish_log("pump:on");

    pumpStopTimeout.detach();
    pumpStopTimeout.attach(callback(pump_timeout_callback), std::chrono::milliseconds(PUMP_WORK_TIME_MS));
}

void pump_off()
{
    bool wasOn = false;

    {
        ScopedLock<Mutex> lock(stateMutex);
        wasOn = g_state.pumpOn;
        pumpRelay = 0;
        g_state.pumpOn = false;
    }

    pumpStopTimeout.detach();

    if (wasOn) {
        printf("Pump OFF\n");
        mqtt_publish_str(TOPIC_PUMP_STATE, "off", MQTT::QOS1, true);
        publish_log("pump:off");
    }
}

void lamp_on()
{
    bool changed = false;

    {
        ScopedLock<Mutex> lock(stateMutex);
        if (!g_state.lampOn) {
            lampRelay = 1;
            g_state.lampOn = true;
            changed = true;
        }
    }

    if (changed) {
        printf("Lamp ON\n");
        mqtt_publish_str(TOPIC_LAMP_STATE, "on", MQTT::QOS1, true);
        publish_log("lamp:on");
    }
}

void lamp_off()
{
    bool changed = false;

    {
        ScopedLock<Mutex> lock(stateMutex);
        if (g_state.lampOn) {
            lampRelay = 0;
            g_state.lampOn = false;
            changed = true;
        }
    }

    if (changed) {
        printf("Lamp OFF\n");
        mqtt_publish_str(TOPIC_LAMP_STATE, "off", MQTT::QOS1, true);
        publish_log("lamp:off");
    }
}

void water_button_pressed()
{
    if (waterButtonDebounceTimer.elapsed_time() < std::chrono::milliseconds(BUTTON_DEBOUNCE_MS)) {
        return;
    }

    waterButtonDebounceTimer.reset();

    {
        ScopedLock<Mutex> lock(stateMutex);
        g_state.waterPresent = !g_state.waterPresent;
    }

    appFlags.set(FLAG_WATER_STATE_CHANGED);
}

void pump_message_arrived(MQTT::MessageData &md)
{
    MQTT::Message &msg = md.message;

    char cmd[32] = {0};
    int len = msg.payloadlen;
    if (len >= (int)sizeof(cmd)) {
        len = sizeof(cmd) - 1;
    }

    memcpy(cmd, msg.payload, len);
    cmd[len] = '\0';

    printf("PUMP CMD: %s\n", cmd);

    if (strcmp(cmd, "on") == 0) {
        pumpAutoMode = false;
        enqueue_command(CMD_PUMP_ON);
    } else if (strcmp(cmd, "off") == 0) {
        pumpAutoMode = false;
        enqueue_command(CMD_PUMP_OFF);
    } else if (strcmp(cmd, "auto") == 0) {
        pumpAutoMode = true;
        enqueue_command(CMD_PUMP_AUTO);
    }
}

void lamp_message_arrived(MQTT::MessageData &md)
{
    MQTT::Message &msg = md.message;

    char cmd[32] = {0};
    int len = msg.payloadlen;
    if (len >= (int)sizeof(cmd)) {
        len = sizeof(cmd) - 1;
    }

    memcpy(cmd, msg.payload, len);
    cmd[len] = '\0';

    printf("LAMP CMD: %s\n", cmd);

    if (strcmp(cmd, "on") == 0) {
        lampAutoMode = false;
        enqueue_command(CMD_LAMP_ON);
    } else if (strcmp(cmd, "off") == 0) {
        lampAutoMode = false;
        enqueue_command(CMD_LAMP_OFF);
    } else if (strcmp(cmd, "auto") == 0) {
        lampAutoMode = true;
        enqueue_command(CMD_LAMP_AUTO);
    }
}

void sensor_loop()
{
    while (true) {
        float temperature = envSensor.readTemperature();
        float soilHumidity = envSensor.readHumidity();
        float light = lightSensor.read();

        {
            ScopedLock<Mutex> lock(stateMutex);
            g_state.temperature = temperature;
            g_state.soilHumidity = soilHumidity;
            g_state.lightLevel = light;
        }

        SystemState s = get_state_snapshot();

        printf("Sensors: T=%.2f Soil=%.2f Light=%.3f Water=%d Pump=%d Lamp=%d\n",
               s.temperature,
               s.soilHumidity,
               s.lightLevel,
               s.waterPresent ? 1 : 0,
               s.pumpOn ? 1 : 0,
               s.lampOn ? 1 : 0);

        if (pumpAutoMode) {
            if (!s.waterPresent && s.pumpOn) {
                enqueue_command(CMD_PUMP_OFF);
            } else if (s.waterPresent && !s.pumpOn && s.soilHumidity <= SOIL_DRY_THRESHOLD) {
                enqueue_command(CMD_PUMP_ON);
            }
        }

        // Автоуправление лампой
        if (lampAutoMode) {
            if (!s.lampOn && s.lightLevel <= LIGHT_DARK_THRESHOLD) {
                enqueue_command(CMD_LAMP_ON);
            } else if (s.lampOn && s.lightLevel >= LIGHT_BRIGHT_THRESHOLD) {
                enqueue_command(CMD_LAMP_OFF);
            }
        }

        ThisThread::sleep_for(std::chrono::milliseconds(SENSOR_READ_PERIOD_MS));
    }
}

bool connect_wifi()
{
    wifi = WiFiInterface::get_default_instance();
    if (!wifi) {
        printf("ERROR: No WiFiInterface found\n");
        return false;
    }

    printf("Connecting to Wi-Fi: %s\n", MBED_CONF_APP_WIFI_SSID);

    int ret = wifi->connect(
        MBED_CONF_APP_WIFI_SSID,
        MBED_CONF_APP_WIFI_PASSWORD,
        NSAPI_SECURITY_WPA_WPA2
    );

    if (ret != 0) {
        printf("Wi-Fi connect error: %d\n", ret);
        return false;
    }

    printf("Wi-Fi connected\n");
    printf("MAC: %s\n", wifi->get_mac_address());
    printf("IP: %s\n", wifi->get_ip_address());
    printf("Netmask: %s\n", wifi->get_netmask());
    printf("Gateway: %s\n", wifi->get_gateway());
    printf("RSSI: %d\n", wifi->get_rssi());

    return true;
}

bool create_and_connect_mqtt()
{
    g_socket = new TCPSocket();
    g_client = new MQTTClient(g_socket);

    SocketAddress addr;
    int rc = wifi->gethostbyname(MQTT_HOSTNAME, &addr);
    if (rc != 0) {
        printf("DNS resolve failed rc=%d\n", rc);
        return false;
    }

    addr.set_port(MQTT_PORT);

    rc = g_socket->open(wifi);
    if (rc != 0) {
        printf("Socket open failed rc=%d\n", rc);
        return false;
    }

    rc = g_socket->connect(addr);
    if (rc != 0) {
        printf("Socket connect failed rc=%d\n", rc);
        return false;
    }

    MQTTPacket_connectData data = MQTTPacket_connectData_initializer;
    data.clientID.cstring = (char*)MQTT_CLIENT_ID;
    data.keepAliveInterval = 20;
    data.cleansession = true;

    rc = g_client->connect(data);
    if (rc != 0) {
        printf("MQTT connect failed rc=%d\n", rc);
        return false;
    }

    rc = g_client->subscribe(TOPIC_PUMP_CMD, MQTT::QOS1, pump_message_arrived);
    if (rc != 0) {
        printf("Subscribe pump failed rc=%d\n", rc);
        return false;
    }

    rc = g_client->subscribe(TOPIC_LAMP_CMD, MQTT::QOS1, lamp_message_arrived);
    if (rc != 0) {
        printf("Subscribe lamp failed rc=%d\n", rc);
        return false;
    }

    {
        ScopedLock<Mutex> lock(stateMutex);
        g_state.mqttConnected = true;
    }

    mqtt_publish_str(TOPIC_PUMP_STATE, "off", MQTT::QOS1, true);
    mqtt_publish_str(TOPIC_LAMP_STATE, "off", MQTT::QOS1, true);
    mqtt_publish_str(TOPIC_WATER, g_state.waterPresent ? "1" : "0", MQTT::QOS1, true);
    publish_status();
    publish_log("system:mqtt_connected");

    printf("MQTT connected and subscribed\n");
    return true;
}

void process_command(CommandType cmd)
{
    switch (cmd) {
        case CMD_PUMP_ON: {
            SystemState s = get_state_snapshot();
            if (!s.waterPresent) {
                mqtt_publish_str(TOPIC_PUMP_STATE, "blocked_no_water", MQTT::QOS1, true);
                publish_log("pump:on_blocked_no_water");
                return;
            }
            pump_on();
            break;
        }

        case CMD_PUMP_OFF:
            pump_off();
            break;

        case CMD_PUMP_AUTO:
            publish_log("pump:auto_enabled");
            break;

        case CMD_LAMP_ON:
            lamp_on();
            break;

        case CMD_LAMP_OFF:
            lamp_off();
            break;

        case CMD_LAMP_AUTO:
            publish_log("lamp:auto_enabled");
            break;

        default:
            break;
    }

    publish_status();
}

void mqtt_loop()
{
    Timer telemetryTimer;
    telemetryTimer.start();

    while (true) {
        if (g_client) {
            int rc = g_client->yield(MQTT_YIELD_PERIOD_MS);
            if (rc != 0) {
                printf("MQTT yield rc=%d\n", rc);
            }
        }

        uint32_t flags = appFlags.get();

        if (flags & FLAG_PUMP_TIMEOUT) {
            appFlags.clear(FLAG_PUMP_TIMEOUT);
            enqueue_command(CMD_PUMP_OFF);
        }

        if (flags & FLAG_WATER_STATE_CHANGED) {
            appFlags.clear(FLAG_WATER_STATE_CHANGED);

            SystemState s = get_state_snapshot();

            printf("Water state toggled: %s\n", s.waterPresent ? "present" : "empty");

            mqtt_publish_str(TOPIC_WATER, s.waterPresent ? "1" : "0", MQTT::QOS1, true);
            publish_log(s.waterPresent ? "water:present" : "water:empty");
            publish_status();

            if (!s.waterPresent) {
                enqueue_command(CMD_PUMP_OFF);
            }
        }

        CommandType cmd;
        while (dequeue_command(cmd)) {
            process_command(cmd);
        }

        if (telemetryTimer.elapsed_time() >= std::chrono::milliseconds(TELEMETRY_PUBLISH_PERIOD_MS)) {
            publish_telemetry();
            publish_status();
            telemetryTimer.reset();
        }

        ThisThread::sleep_for(50ms);
    }
}

int main()
{
    printf("Smart gardener controller started\n");

    pumpRelay = 0;
    lampRelay = 0;

    waterButtonDebounceTimer.start();
    waterButton.fall(callback(water_button_pressed));

    if (!connect_wifi()) {
        printf("Fatal: Wi-Fi failed\n");
        return -1;
    }

    if (!create_and_connect_mqtt()) {
        printf("Fatal: MQTT failed\n");
        return -2;
    }

    sensorThread.start(sensor_loop);
    mqttThread.start(mqtt_loop);

    while (true) {
        ThisThread::sleep_for(1s);
    }
}