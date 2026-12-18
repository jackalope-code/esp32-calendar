/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <esp_err.h>
#include <stdbool.h>

#define MAX_NETWORKS 20
#define MAX_SSID_LEN 32

typedef struct {
    char ssid[MAX_SSID_LEN];
    int8_t rssi;
    uint8_t auth_mode;
} wifi_network_t;

typedef void (*wifi_scan_callback_t)(wifi_network_t *networks, int count);

/**
 * @brief Initialize WiFi manager in station mode
 * @return ESP_OK on success
 */
esp_err_t wifi_manager_init(void);

/**
 * @brief Start WiFi network scan
 * @param callback Function to call when scan completes
 * @return ESP_OK on success
 */
esp_err_t wifi_scan_networks(wifi_scan_callback_t callback);

/**
 * @brief Get the currently selected network SSID
 * @return Pointer to SSID string (valid until next selection)
 */
const char* wifi_get_selected_ssid(void);

/**
 * @brief Set the selected network SSID
 * @param ssid Network SSID to select
 */
void wifi_set_selected_ssid(const char *ssid);

/**
 * @brief Connect to WiFi network with given credentials
 * @param ssid Network SSID
 * @param password Network password
 * @return ESP_OK on success
 */
esp_err_t wifi_connect(const char *ssid, const char *password);

/**
 * @brief Disconnect from WiFi
 * @return ESP_OK on success
 */
esp_err_t wifi_disconnect(void);

/**
 * @brief Check if WiFi is connected
 * @return true if connected, false otherwise
 */
bool wifi_is_connected(void);

/**
 * @brief Check if WiFi has an IP address assigned
 * @return true if IP address is assigned, false otherwise
 */
bool wifi_has_ip(void);

/**
 * @brief Get connection status callback type
 */
typedef void (*wifi_status_callback_t)(bool connected, const char *ip_address);

/**
 * @brief Register callback for WiFi connection status changes
 * @param callback Function to call when connection status changes
 */
void wifi_set_status_callback(wifi_status_callback_t callback);

/**
 * @brief Auto-connect to saved WiFi network on startup
 * @return ESP_OK if credentials found and connection initiated
 */
esp_err_t wifi_auto_connect(void);

/**
 * @brief Set WiFi power save mode
 * @param enable true to enable power save mode, false to disable
 * @return ESP_OK on success
 */
esp_err_t wifi_set_power_save(bool enable);

/**
 * @brief Get current WiFi power save mode
 * @return true if power save is enabled, false otherwise
 */
bool wifi_get_power_save(void);

/**
 * @brief Get AP-provided comeback time in milliseconds
 * @return comeback time in milliseconds, or 0 if no specific time provided
 */
int wifi_get_comeback_time_ms(void);

#endif // WIFI_MANAGER_H
