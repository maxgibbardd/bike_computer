// Bike computer firmware
// Reads NMEA sentences from the GPS over UART1 and prints them raw
// Stage 1 step 1, no parsing yet

#include <stdio.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// GPS. the wing solders these pins, so they aren't a choice
#define GPS_UART UART_NUM_1
#define GPS_BAUD 9600
#define GPS_TX_PIN 39
#define GPS_RX_PIN 38
#define GPS_RX_BUF_SIZE 1024    // driver's background buffer, in bytes
#define GPS_READ_CHUNK_SIZE 128 // how much we copy out per read
#define GPS_READ_TIMEOUT_MS 100

#define LED_PIN GPIO_NUM_13
#define LED_BLINK_MS 250

// stack size is in bytes here, not words like plain FreeRTOS
#define TASK_STACK_BYTES 2048
#define TASK_PRIORITY 5

static void read_nmea(void *arg)
{
    const uart_config_t gps_uart_cfg =
        {
            .baud_rate = GPS_BAUD,
            .data_bits = UART_DATA_8_BITS,
            .parity = UART_PARITY_DISABLE,
            .stop_bits = UART_STOP_BITS_1,
            .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
            .source_clk = UART_SCLK_DEFAULT,
        };

    ESP_ERROR_CHECK(uart_driver_install(GPS_UART, GPS_RX_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(GPS_UART, &gps_uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(GPS_UART, GPS_TX_PIN, GPS_RX_PIN,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    uint8_t nmea_buf[GPS_READ_CHUNK_SIZE];

    while (1)
    {
        // the read is also the wait. it comes back as soon as bytes arrive,
        // or after the timeout if nothing does, so no vTaskDelay needed
        // reading one byte short leaves room for the terminator below,
        // so a full read can't overflow
        int read_bytes = uart_read_bytes(GPS_UART, nmea_buf,
                                         sizeof(nmea_buf) - 1,
                                         pdMS_TO_TICKS(GPS_READ_TIMEOUT_MS));
        if (read_bytes > 0)
        {
            nmea_buf[read_bytes] = '\0';
            printf("Message: %s\n", (char *)nmea_buf);
        }
    }
}

static void toggle_led(void *arg)
{
    int led_level = 0;

    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

    // heartbeat. if this stops blinking, something's hung
    while (1)
    {
        led_level = !led_level;
        gpio_set_level(LED_PIN, led_level);
        vTaskDelay(pdMS_TO_TICKS(LED_BLINK_MS));
    }
}

void app_main(void)
{
    xTaskCreate(toggle_led, "toggle_led", TASK_STACK_BYTES, NULL, TASK_PRIORITY, NULL);
    xTaskCreate(read_nmea, "read_nmea", TASK_STACK_BYTES, NULL, TASK_PRIORITY, NULL);
}