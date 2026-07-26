#ifndef CHRONODOT_H
#define CHRONODOT_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// DS3231 I2C address
#define CHRONODOT_I2C_ADDR 0x68

// Initialize Chronodot DS3231 RTC
esp_err_t chronodot_init(void);

// Set time on Chronodot
// year: 0-99 (2000-2099)
// month: 1-12
// day: 1-31
// hour: 0-23
// minute: 0-59
// second: 0-59
esp_err_t chronodot_set_time(uint8_t year, uint8_t month, uint8_t day, 
                              uint8_t hour, uint8_t minute, uint8_t second);

// Get time from Chronodot (for future use)
esp_err_t chronodot_get_time(uint8_t *year, uint8_t *month, uint8_t *day,
                              uint8_t *hour, uint8_t *minute, uint8_t *second);

#ifdef __cplusplus
}
#endif

#endif // CHRONODOT_H
