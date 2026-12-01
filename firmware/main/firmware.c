// Bike computer firmware

#include <stdio.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nmea.h"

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

static const char *TAG = "gps";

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
        // determine number of read bytes until the timeout
        int read_bytes = uart_read_bytes(GPS_UART, nmea_buf,
                                         sizeof(nmea_buf),
                                         pdMS_TO_TICKS(GPS_READ_TIMEOUT_MS));

        // loop one character at a time until you reach
        // a full sentence, then log the sentence
        for (int i = 0; i < read_bytes; i++)
        {
            uint8_t b = nmea_buf[i];
            if (nmea_feed_byte(b))
            {
                ESP_LOGI(TAG, "%s", nmea_sentence());
            }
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