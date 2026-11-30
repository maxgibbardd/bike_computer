#include "stdio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"

#define GPS_BAUD 9600
#define GPS_UART UART_NUM_1
#define GPS_TX_PIN 39
#define GPS_RX_PIN 38
#define GPS_RX_BUF_SIZE 1024
#define GPS_READ_CHUNK_SIZE 128
#define GPS_READ_TIMEOUT_MS 100
#define LED_PIN GPIO_NUM_13

void read_nmea(void *arg)
{
    // configure the driver
    uart_config_t gps_uart =
        {
            .baud_rate = GPS_BAUD,
            .data_bits = UART_DATA_8_BITS,
            .parity = UART_PARITY_DISABLE,
            .stop_bits = UART_STOP_BITS_1,
            .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
            .source_clk = UART_SCLK_DEFAULT};

    // install, configure, and set the pin for the UART msg
    ESP_ERROR_CHECK(uart_driver_install(GPS_UART, GPS_RX_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(GPS_UART, &gps_uart));
    ESP_ERROR_CHECK(uart_set_pin(GPS_UART, GPS_TX_PIN, GPS_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    // initialize message buffer
    uint8_t nmea_buf[GPS_READ_CHUNK_SIZE];

    while (1)
    {
        // wait at most the read timeout so the task stays responsive
        // returns early when bytes arrive
        // '- 1' leaves room for terminator to prevent overflow
        int read_bytes = uart_read_bytes(GPS_UART, nmea_buf, sizeof(nmea_buf) - 1, pdMS_TO_TICKS(GPS_READ_TIMEOUT_MS));
        if (read_bytes > 0)
        {
            nmea_buf[read_bytes] = '\0';
            printf("Message: %s\n", nmea_buf);
        }
    }
}

void toggle_led(void *arg)
{
    int led_level = 0;

    // set led pin as an output
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

    // toggle the LED every 250 ms
    while (1)
    {
        led_level = !led_level;
        gpio_set_level(LED_PIN, led_level);
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

void print_sec(void *arg)
{
    float sec = 0.0;

    // print the seconds passed every 1000 ms
    while (1)
    {
        printf("%.1fs\n", sec);
        vTaskDelay(pdMS_TO_TICKS(1000));
        sec += 1.0;
    }
}

void app_main(void)
{
    static xTaskCreate(toggle_led, "toggle_led", 2048, NULL, 5, NULL); // Toggles red LED
    static xTaskCreate(print_sec, "print_sec", 2048, NULL, 5, NULL);   // Print seconds
    static xTaskCreate(read_nmea, "read_nmea", 2048, NULL, 5, NULL);   // Read and print GPS
}