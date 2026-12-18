#include "chronodot.h"
#include "driver/i2c.h"
#include "esp_log.h"
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
#include "sys/time.h"
#include <string.h>
#include <time.h>
// ai-generated-end

static const char *TAG = "chronodot";

// I2C configuration
#define I2C_MASTER_NUM 0
#define I2C_MASTER_TIMEOUT_MS 1000

// Helper function to convert decimal to BCD
static uint8_t dec_to_bcd(uint8_t val) {
    return ((val / 10) << 4) | (val % 10);
}

// Helper function to convert BCD to decimal
static uint8_t bcd_to_dec(uint8_t val) {
    return ((val >> 4) * 10) + (val & 0x0F);
}

esp_err_t chronodot_init(void) {
    ESP_LOGI(TAG, "Chronodot init - using existing I2C bus");
    // I2C is already initialized by waveshare_rgb_lcd_port.c
    return ESP_OK;
}

esp_err_t chronodot_set_time(uint8_t year, uint8_t month, uint8_t day,
                              uint8_t hour, uint8_t minute, uint8_t second) {
    uint8_t data[8];
    
    // Register address (0x00) followed by time data
    data[0] = 0x00;                    // Start at register 0x00
    data[1] = dec_to_bcd(second);      // 0x00: Seconds
    data[2] = dec_to_bcd(minute);      // 0x01: Minutes
    data[3] = dec_to_bcd(hour);        // 0x02: Hours (24h format)
    data[4] = 0x01;                    // 0x03: Day of week (1=Sunday, etc.)
    data[5] = dec_to_bcd(day);         // 0x04: Date
    data[6] = dec_to_bcd(month);       // 0x05: Month
    data[7] = dec_to_bcd(year);        // 0x06: Year
    
    // Write to DS3231 registers starting at 0x00
    esp_err_t err = i2c_master_write_to_device(I2C_MASTER_NUM, CHRONODOT_I2C_ADDR,
                                                  data, 8, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write time to Chronodot: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Time set to %02d/%02d/%02d %02d:%02d:%02d", month, day, year, hour, minute, second);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        uint8_t status_reg = 0x0F;
        uint8_t status = 0;
        if (i2c_master_write_read_device(I2C_MASTER_NUM, CHRONODOT_I2C_ADDR,
                                         &status_reg, 1, &status, 1,
                                         I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS) == ESP_OK) {
            uint8_t clear_osf[2] = { 0x0F, (uint8_t)(status & (uint8_t)~0x80) };
            i2c_master_write_to_device(I2C_MASTER_NUM, CHRONODOT_I2C_ADDR,
                                       clear_osf, 2, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
        }
// ai-generated-end
    }
    
    return err;
}

esp_err_t chronodot_get_time(uint8_t *year, uint8_t *month, uint8_t *day,
                              uint8_t *hour, uint8_t *minute, uint8_t *second) {
    uint8_t reg_addr = 0x00;
    uint8_t data[7];
    
    // Write register address, then read 7 bytes
    esp_err_t err = i2c_master_write_read_device(I2C_MASTER_NUM, CHRONODOT_I2C_ADDR,
                                                  &reg_addr, 1, data, 7, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
    
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read time from Chronodot: %s", esp_err_to_name(err));
        return err;
    }
    
    // Convert from BCD to decimal
    *second = bcd_to_dec(data[0] & 0x7F);  // Mask bit 7 ( oscillator stop flag)
    *minute = bcd_to_dec(data[1]);
    *hour = bcd_to_dec(data[2] & 0x3F);    // Mask 12/24h bit
    *day = bcd_to_dec(data[4]);
    *month = bcd_to_dec(data[5] & 0x1F);  // Mask century bit
    *year = bcd_to_dec(data[6]);
    
    // Validate BCD conversion (values should be reasonable)
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (*second > 59 || *minute > 59 || *hour > 23 || *day < 1 || *day > 31 || *month < 1 || *month > 12 || *year > 99) {
// ai-generated-end
        ESP_LOGW(TAG, "Invalid BCD conversion - raw data: %02x %02x %02x %02x %02x %02x %02x", 
                 data[0], data[1], data[2], data[3], data[4], data[5], data[6]);
        return ESP_ERR_INVALID_RESPONSE;
    }
    
    ESP_LOGI(TAG, "Time read: %02d/%02d/%02d %02d:%02d:%02d", *month, *day, *year, *hour, *minute, *second);
    
    return ESP_OK;
}

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
bool chronodot_clock_is_set(void)
{
    uint8_t status_reg = 0x0F;
    uint8_t status = 0;
    esp_err_t err = i2c_master_write_read_device(I2C_MASTER_NUM, CHRONODOT_I2C_ADDR,
                                                 &status_reg, 1, &status, 1,
                                                 I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read Chronodot status: %s", esp_err_to_name(err));
        return false;
    }

    // DS3231 status register 0x0F bit 7 is the oscillator-stop flag.
    if (status & 0x80) {
        ESP_LOGW(TAG, "Chronodot oscillator-stop flag is set; clock needs to be set");
        return false;
    }

    uint8_t year, month, day, hour, minute, second;
    if (chronodot_get_time(&year, &month, &day, &hour, &minute, &second) != ESP_OK) {
        return false;
    }

    return true;
}

esp_err_t chronodot_apply_system_time(uint8_t year, uint8_t month, uint8_t day,
                                      uint8_t hour, uint8_t minute, uint8_t second)
{
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = (int)year + 100;
    t.tm_mon = (int)month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = second;
    t.tm_isdst = -1;

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    // Fields are UTC after timezone conversion. timezone_init sets TZ to UTC0.
// ai-generated-end
    time_t epoch = mktime(&t);
    if (epoch < 0) {
        ESP_LOGE(TAG, "Failed to convert Chronodot time to system time");
        return ESP_FAIL;
    }

    struct timeval tv = {
        .tv_sec = epoch,
        .tv_usec = 0,
    };
    if (settimeofday(&tv, NULL) != 0) {
        ESP_LOGE(TAG, "Failed to set system time from Chronodot");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "System time set from Chronodot: %02d/%02d/%02d %02d:%02d:%02d",
             month, day, year, hour, minute, second);
    return ESP_OK;
}

esp_err_t chronodot_sync_system_time(void)
{
    if (!chronodot_clock_is_set()) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t year, month, day, hour, minute, second;
    esp_err_t err = chronodot_get_time(&year, &month, &day, &hour, &minute, &second);
    if (err != ESP_OK) {
        return err;
    }

    return chronodot_apply_system_time(year, month, day, hour, minute, second);
}
// ai-generated-end
