/* WiFi Example
 * Copyright (c) 2016 ARM Limited
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "mbed.h"
#include "Sht31.h"
#include "MQTTmbed.h"
#include "MQTTClientMbedOs.h"

#define TRIGGER_H_STATE 50 
#define WAIT_FOR_HUMIDITY 10

#define MBED_CONF_APP_WIFI_SSID "Keenetic-5063"
#define MBED_CONF_APP_WIFI_PASSWORD "iwVRU39b"

#define MQTT_HOSTNAME "192.168.1.42"
#define MQTT_PORT 1883

#define HUMIDITY_TOPIC "/class/stand4/humidity"
#define PUMP_TOPIC "/class/stand4/pump"

WiFiInterface *wifi;
MQTTClient *g_client;
volatile bool doWater = false; // команда с брокера
volatile float currentH;

Thread        threadSensor;
Thread        threadPump;

Sht31         TempSensor(I2C_SDA, I2C_SCL); // датчик влажности
DigitalOut pumpRelay(D10, 0); // Реле

void pump_on() {
    pumpRelay = 1;
    printf("Pump ON\n");
}

void pump_off() {
    pumpRelay = 0;
    printf("Pump OFF\n");
}

void check_humidity()
{
    while (true) {
        currentH = TempSensor.readHumidity();
        printf("current_humidity: %f\n\r", currentH);

        char buf[32];
        sprintf(buf, "%.2f", currentH); // дать точность 2 знака

        MQTT::Message message;
        message.qos = MQTT::QOS0;
        message.retained = false;
        message.dup = false;
        message.payload = (void*)buf;
        message.payloadlen = strlen(buf)+1;

        int rc = g_client->publish(HUMIDITY_TOPIC, message);
        if (rc != 0)
            printf("Publish error: %d\n", rc);

        thread_sleep_for(WAIT_FOR_HUMIDITY);
    }
}

void pump_message_arrived(MQTT::MessageData &md)
{
    MQTT::Message &msg = md.message;
    char *cmd = (char*)msg.payload;
    int len = msg.payloadlen;

    printf("PUMP command received: %.*s\n", len, cmd);

    bool isWatering = (strncmp(cmd, "watering", strlen("watering")) == 0);
    bool isForce    = (strncmp(cmd, "do",       strlen("do")) == 0);
    bool isStop     = (strncmp(cmd, "stop",     strlen("stop")) == 0);

    if (isWatering && currentH >= TRIGGER_H_STATE) {
        doWater = true;
        return;
    }

    if (isForce) {
        doWater = true;
        return;
    }

    if (isStop) {
        doWater = false;
        return;
    }
}

void try_run_pump_command()
{
    while (true) {
        g_client->yield(100);

        if (doWater) {
            printf("EXECUTE WATERING ACTION!\n");

            pump_on();
            thread_sleep_for(3000);
            pump_off();

            doWater = false;

            MQTT::Message msg;
            msg.qos = MQTT::QOS2;
            msg.retained = true;
            msg.payload = (void*)"stop";
            msg.payloadlen = strlen("stop");

            g_client->publish(PUMP_TOPIC, msg);

            printf("WATERING FINISHED -> stop sent\n");
        }
    }
}

bool try_connect_wifi()
{
    wifi = WiFiInterface::get_default_instance();
    if (!wifi) {
        printf("ERROR: No WiFiInterface found.\n");
        return false;
    }

    printf("\nConnecting to %s...\n", MBED_CONF_APP_WIFI_SSID);
    int ret = wifi->connect(MBED_CONF_APP_WIFI_SSID, MBED_CONF_APP_WIFI_PASSWORD, NSAPI_SECURITY_WPA_WPA2);
    if (ret != 0) {
        printf("\nConnection error: %d\n", ret);
        return false;
    }

    printf("Success\n\n");
    printf("MAC: %s\n", wifi->get_mac_address());
    printf("IP: %s\n", wifi->get_ip_address());
    printf("Netmask: %s\n", wifi->get_netmask());
    printf("Gateway: %s\n", wifi->get_gateway());
    printf("RSSI: %d\n\n", wifi->get_rssi());
    return true;
}

void create_mqtt_client()
{
    TCPSocket *socket = new TCPSocket();
    g_client = new MQTTClient(socket);

    SocketAddress a;
    wifi->gethostbyname(MQTT_HOSTNAME, &a);
    a.set_port(MQTT_PORT);

    socket->open(wifi);
    socket->connect(a);
}

int main()
{
    printf("MQTT-based gardener example\n");

    if (!try_connect_wifi()) return -1;

    create_mqtt_client();

    MQTTPacket_connectData data = MQTTPacket_connectData_initializer;
    data.clientID.cstring = (char*)"stand4-controller";

    g_client->connect(data);

    g_client->subscribe(PUMP_TOPIC, MQTT::QOS0, pump_message_arrived);

    threadSensor.start(check_humidity);
    threadPump.start(try_run_pump_command);
}
