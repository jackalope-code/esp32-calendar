/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include "wifi_manager.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include <string.h>

static const char *TAG = "wifi_manager";

static wifi_network_t g_networks[MAX_NETWORKS];
static int g_network_count = 0;
static char g_selected_ssid[MAX_SSID_LEN] = {0};
static wifi_scan_callback_t g_scan_callback = NULL;
static wifi_status_callback_t g_status_callback = NULL;
static bool g_is_connected = false;
static char g_ip_address[16] = {0};

// NVS namespace for WiFi credentials
#define WIFI_NVS_NAMESPACE "wifi_creds"
#define NVS_KEY_SSID "wifi_ssid"
#define NVS_KEY_PASSWORD "wifi_password"
#define NVS_KEY_POWER_SAVE "wifi_power_save"

static bool g_power_save_enabled = false;
static int g_comeback_time_ms = 0;  // AP-provided comeback time in milliseconds

static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_SCAN_DONE) {
        wifi_event_sta_scan_done_t *event = (wifi_event_sta_scan_done_t *)event_data;
        
        if (!event->status) {
            uint16_t number = event->number;
            wifi_ap_record_t *ap_records = malloc(sizeof(wifi_ap_record_t) * number);
            
            if (ap_records) {
                esp_wifi_scan_get_ap_records(&number, ap_records);
                
                g_network_count = (number > MAX_NETWORKS) ? MAX_NETWORKS : number;
                for (int i = 0; i < g_network_count; i++) {
                    strncpy(g_networks[i].ssid, (char *)ap_records[i].ssid, MAX_SSID_LEN - 1);
                    g_networks[i].ssid[MAX_SSID_LEN - 1] = '\0';
                    g_networks[i].rssi = ap_records[i].rssi;
                    g_networks[i].auth_mode = ap_records[i].authmode;
                }
                
                free(ap_records);
                
                ESP_LOGI(TAG, "Scan complete: %d networks found", g_network_count);
                
                if (g_scan_callback) {
                    g_scan_callback(g_networks, g_network_count);
                }
            } else {
                ESP_LOGE(TAG, "Failed to allocate memory for AP records");
            }
        } else {
            ESP_LOGE(TAG, "Scan failed with status: %d", event->status);
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WiFi station started");
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        g_is_connected = false;
        memset(g_ip_address, 0, sizeof(g_ip_address));
        
        // Check if disconnection reason is temporary (AP asked to wait)
        wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)event_data;
        if (event->reason == WIFI_REASON_ASSOC_LEAVE) {
            // AP sent deauth with comeback time - use shorter retry delay
            g_comeback_time_ms = 2000;  // Default to 2 seconds for AP comeback
            ESP_LOGI(TAG, "WiFi disconnected (AP comeback), will retry in %d ms", g_comeback_time_ms);
        } else {
            g_comeback_time_ms = 0;  // No specific comeback time
            ESP_LOGI(TAG, "WiFi disconnected (reason: %d)", event->reason);
        }
        
        if (g_status_callback) {
            g_status_callback(false, NULL);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        snprintf(g_ip_address, sizeof(g_ip_address), IPSTR, IP2STR(&event->ip_info.ip));
        g_is_connected = true;
        ESP_LOGI(TAG, "WiFi connected with IP: %s", g_ip_address);
        if (g_status_callback) {
            g_status_callback(true, g_ip_address);
        }
    }
}

esp_err_t wifi_manager_init(void)
{
    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    esp_netif_create_default_wifi_sta();
    
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));
    
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    
    // Load power save setting from NVS and apply it
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err == ESP_OK) {
        uint8_t power_save = 0;
        err = nvs_get_u8(nvs_handle, NVS_KEY_POWER_SAVE, &power_save);
        if (err == ESP_OK) {
            g_power_save_enabled = (power_save == 1);
            esp_wifi_set_ps(g_power_save_enabled ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
            ESP_LOGI(TAG, "WiFi power save mode %s from NVS", g_power_save_enabled ? "enabled" : "disabled");
        }
        nvs_close(nvs_handle);
    } else {
        // Default to no power save if not set
        g_power_save_enabled = false;
        esp_wifi_set_ps(WIFI_PS_NONE);
        ESP_LOGI(TAG, "WiFi power save mode disabled (default)");
    }
    
    ESP_LOGI(TAG, "WiFi manager initialized");
    return ESP_OK;
}

esp_err_t wifi_scan_networks(wifi_scan_callback_t callback)
{
    g_scan_callback = callback;
    
    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active.min = 100,
        .scan_time.active.max = 5000,
    };
    
    esp_err_t err = esp_wifi_scan_start(&scan_config, false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start scan: %s", esp_err_to_name(err));
    }
    
    return err;
}

const char* wifi_get_selected_ssid(void)
{
    return g_selected_ssid;
}

void wifi_set_selected_ssid(const char *ssid)
{
    if (ssid) {
        strncpy(g_selected_ssid, ssid, MAX_SSID_LEN - 1);
        g_selected_ssid[MAX_SSID_LEN - 1] = '\0';
        ESP_LOGI(TAG, "Selected network: %s", g_selected_ssid);
    }
}

// Store WiFi credentials in NVS
static esp_err_t wifi_store_credentials(const char *ssid, const char *password)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS namespace: %s", esp_err_to_name(err));
        return err;
    }
    
    err = nvs_set_str(nvs_handle, NVS_KEY_SSID, ssid);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save SSID: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }
    
    err = nvs_set_str(nvs_handle, NVS_KEY_PASSWORD, password);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save password: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }
    
    err = nvs_commit(nvs_handle);
    nvs_close(nvs_handle);
    
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "WiFi credentials saved to NVS");
    }
    
    return err;
}

// Load WiFi credentials from NVS
static esp_err_t wifi_load_credentials(char *ssid, size_t ssid_len, char *password, size_t password_len)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No saved WiFi credentials found");
        return err;
    }
    
    size_t required_size = ssid_len;
    err = nvs_get_str(nvs_handle, NVS_KEY_SSID, ssid, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to load SSID: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }
    
    required_size = password_len;
    err = nvs_get_str(nvs_handle, NVS_KEY_PASSWORD, password, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to load password: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }
    
    nvs_close(nvs_handle);
    ESP_LOGI(TAG, "WiFi credentials loaded from NVS");
    return ESP_OK;
}

esp_err_t wifi_connect(const char *ssid, const char *password)
{
    if (!ssid || !password) {
        ESP_LOGE(TAG, "Invalid SSID or password");
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "=== WiFi Connection Attempt ===");
    ESP_LOGI(TAG, "SSID: %s", ssid);
    ESP_LOGI(TAG, "Password: ********");
    
    // Store credentials in NVS
    esp_err_t err = wifi_store_credentials(ssid, password);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to store credentials in NVS: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Credentials stored in NVS successfully");
    }
    
    // Configure WiFi
    wifi_config_t wifi_config = {
        .sta = {
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
    
    err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set WiFi config: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "WiFi config set successfully");
    
    // Disconnect first if already connected
    if (wifi_is_connected()) {
        ESP_LOGI(TAG, "Already connected, disconnecting first...");
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(500)); // Wait for disconnect
    }
    
    err = esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initiate connection: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "WiFi connection initiated, waiting for IP...");
    
    return ESP_OK;
}

esp_err_t wifi_disconnect(void)
{
    ESP_LOGI(TAG, "Disconnecting from WiFi");
    return esp_wifi_disconnect();
}

bool wifi_is_connected(void)
{
    return g_is_connected;
}

bool wifi_has_ip(void)
{
    return g_ip_address[0] != '\0';
}

void wifi_set_status_callback(wifi_status_callback_t callback)
{
    g_status_callback = callback;
}

esp_err_t wifi_set_power_save(bool enable)
{
    esp_err_t err = esp_wifi_set_ps(enable ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set power save mode: %s", esp_err_to_name(err));
        return err;
    }
    
    g_power_save_enabled = enable;
    
    // Persist to NVS
    nvs_handle_t nvs_handle;
    err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err == ESP_OK) {
        nvs_set_u8(nvs_handle, NVS_KEY_POWER_SAVE, enable ? 1 : 0);
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
        ESP_LOGI(TAG, "WiFi power save mode %s and persisted to NVS", enable ? "enabled" : "disabled");
    } else {
        ESP_LOGW(TAG, "Failed to persist power save mode to NVS: %s", esp_err_to_name(err));
    }
    
    return ESP_OK;
}

bool wifi_get_power_save(void)
{
    return g_power_save_enabled;
}

int wifi_get_comeback_time_ms(void)
{
    return g_comeback_time_ms;
}

esp_err_t wifi_auto_connect(void)
{
    ESP_LOGI(TAG, "=== WiFi Auto-Connect on Startup ===");
    
    char ssid[MAX_SSID_LEN] = {0};
    char password[64] = {0};
    
    esp_err_t err = wifi_load_credentials(ssid, sizeof(ssid), password, sizeof(password));
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Found saved WiFi credentials");
        ESP_LOGI(TAG, "SSID: %s", ssid);
        ESP_LOGI(TAG, "Password: ********");
        
        // Attempt connection with retries: 6 attempts
        int max_retries = 6;
        int default_retry_delay_ms = 10000;
        
        for (int attempt = 1; attempt <= max_retries; attempt++) {
            ESP_LOGI(TAG, "Connection attempt %d/%d", attempt, max_retries);
            
            err = wifi_connect(ssid, password);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Failed to initiate connection on attempt %d: %s", attempt, esp_err_to_name(err));
                if (attempt < max_retries) {
                    int delay_ms = (g_comeback_time_ms > 0) ? g_comeback_time_ms : default_retry_delay_ms;
                    ESP_LOGI(TAG, "Waiting %d ms before retry...", delay_ms);
                    vTaskDelay(pdMS_TO_TICKS(delay_ms));
                    g_comeback_time_ms = 0;  // Reset after using
                }
                continue;
            }
            
            // Wait for connection with timeout
            int wait_seconds = 10;
            for (int i = 0; i < wait_seconds; i++) {
                if (wifi_has_ip()) {
                    ESP_LOGI(TAG, "WiFi connected successfully on attempt %d", attempt);
                    return ESP_OK;
                }
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
            
            ESP_LOGW(TAG, "Connection attempt %d timed out waiting for IP", attempt);
            
            if (attempt < max_retries) {
                int delay_ms = (g_comeback_time_ms > 0) ? g_comeback_time_ms : default_retry_delay_ms;
                ESP_LOGI(TAG, "Waiting %d ms before retry...", delay_ms);
                vTaskDelay(pdMS_TO_TICKS(delay_ms));
                g_comeback_time_ms = 0;  // Reset after using
            }
        }
        
        ESP_LOGE(TAG, "Failed to connect after %d attempts", max_retries);
        return ESP_ERR_TIMEOUT;
    } else {
        ESP_LOGI(TAG, "No saved WiFi credentials found, skipping auto-connect");
    }
    
    return err;
}
