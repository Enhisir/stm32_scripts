#include "DigitalOut.h"
#include "mbed.h"
#include "Sht31.h"
#include "mbed_thread.h"

#define ERROR_H_STATE 50.0
#define DEFAULT_BLINK_PERIOD 500
#define ERROR_BLINK_PERIOD 100
#define WAIT_FOR_HUMIDITY 10

Thread threadSensor;
Sht31  TempSensor(I2C_SDA, I2C_SCL); // датчик влажности

Thread threadLed;
DigitalOut Led1(LED1); // внутренняя лампочка

double blinkPeriod = DEFAULT_BLINK_PERIOD;

void check_humidity()
{
    while (true) {
        float h = TempSensor.readHumidity();
        printf("current_humidity: %f\n\r", h);
        if (h > ERROR_H_STATE) {
            printf("CRTITICAL HUMIDITY LEVEL!!!\n\r");
            blinkPeriod = ERROR_BLINK_PERIOD;
        }
        else {
            blinkPeriod = DEFAULT_BLINK_PERIOD;
        }
        thread_sleep_for(WAIT_FOR_HUMIDITY);
    }
}

void blink()
{
    while (true) {
        Led1 = !Led1;
        thread_sleep_for(blinkPeriod);
    }
}


int main()
{
        threadLed.start(blink);
    threadSensor.start(check_humidity);
}
