#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/gpio.h>
#include "driver/uart.h"

void read_GPS(void *arg)
{
    // configure the driver
    uart_config_t gps_uart =
        {
            .baud_rate = 9600,
            .data_bits = UART_DATA_8_BITS,
            .parity = UART_PARITY_DISABLE,
            .stop_bits = UART_STOP_BITS_1,
            .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
            .source_clk = UART_SCLK_DEFAULT};

    // install, configure, and set the pin for the UART msg
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &gps_uart));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, 39, 38, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    // initialize message buffer
    uint8_t gps_msg_buf[128];

    while (1)
    {
        // read and print bytes
        int read_bytes = uart_read_bytes(UART_NUM_1, gps_msg_buf, sizeof(gps_msg_buf) - 1, pdMS_TO_TICKS(100));
        if (read_bytes > 0)
        {
            gps_msg_buf[read_bytes] = '\0';
            printf("Message: %s\n", gps_msg_buf);
        }
    }
}

void toggle_LED(void *arg)
{
    int LED_level = 0;

    // set pin 13 as an output
    gpio_set_direction(GPIO_NUM_13, GPIO_MODE_OUTPUT);

    // flip the LED every 250 ms
    while (1)
    {
        LED_level = !LED_level;
        gpio_set_level(GPIO_NUM_13, LED_level);
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

void print_sec(void *arg)
{
    float sec = 0.0;

    // print the seconds passed every 2000ms
    while (1)
    {
        printf("%.1fs\n", sec);
        vTaskDelay(pdMS_TO_TICKS(1000));
        sec += 1.0;
    }
}

void app_main(void)
{
    xTaskCreate(toggle_LED, "toggle_LED", 2048, NULL, 5, NULL); // Toggles red LED
    xTaskCreate(print_sec, "print_sec", 2048, NULL, 5, NULL);   // Print seconds
    xTaskCreate(read_GPS, "read_GPS", 2048, NULL, 5, NULL);     // Read and print GPS
}