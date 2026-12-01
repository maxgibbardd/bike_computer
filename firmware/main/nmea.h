#pragma once

#include <stdbool.h>
#include <stdint.h>

bool nmea_feed_byte(uint8_t byte);
const char *nmea_sentence(void);