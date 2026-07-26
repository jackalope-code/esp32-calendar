#include "chronodot.h"
#include "driver/i2c.h"
#include "esp_log.h"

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
    if (*second > 59 || *minute > 59 || *hour > 23 || *day > 31 || *month > 12 || *year > 99) {
        ESP_LOGW(TAG, "Invalid BCD conversion - raw data: %02x %02x %02x %02x %02x %02x %02x", 
                 data[0], data[1], data[2], data[3], data[4], data[5], data[6]);
        return ESP_ERR_INVALID_RESPONSE;
    }
    
    ESP_LOGI(TAG, "Time read: %02d/%02d/%02d %02d:%02d:%02d", *month, *day, *year, *hour, *minute, *second);
    
    return ESP_OK;
}
