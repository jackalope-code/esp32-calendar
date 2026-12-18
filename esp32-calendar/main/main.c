/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include "waveshare_rgb_lcd_port.h"
#include "ui.h"
#include "wifi_manager.h"
#include "chronodot.h"
#include "gcal_api.h"
#include "gcal_oauth.h"
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
#include "timezone.h"
// ai-generated-end
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "screens/ui_Screen1.h"
#include "screens/ui_Screen2.h"
#include "screens/ui_Screen3.h"
#include "screens/ui_Screen4.h"
#include "screens/ui_Screen5.h"
#include "screens/ui_Screen6.h"
#include "screens/ui_Screen7.h"
#include "screens/ui_Screen8.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <string.h>
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
#include <time.h>
// ai-generated-end

static const char *MAIN_TAG = "main";

static esp_timer_handle_t chronodot_update_timer;

// Calendar checkbox context
typedef struct {
    lv_obj_t *checkbox;
    char calendar_id[256];
} calendar_checkbox_t;

static calendar_checkbox_t g_calendar_checkboxes[MAX_CALENDARS];
static int g_calendar_checkbox_count = 0;

// NVS namespace for calendar settings
#define CALENDAR_NVS_NAMESPACE "calendar"
#define CALENDAR_NVS_KEY "selected"

// Forward declarations
static void populate_calendar_checkboxes_ui_cb(lv_timer_t * timer);
static void calendar_populate_fetch_task(void *pvParameters);
static void event_load_timer_cb(lv_timer_t * timer);
static void event_fetch_task(void *pvParameters);
static void month_fetch_task(void *pvParameters);
static void load_month_events(int year, int month);
static void store_calendar_colors(const gcal_calendar_t *calendars, int count);
static void ui_event_Screen2_Calendars_clicked(lv_event_t * e);
static void ui_event_Screen2_WiFiPower_clicked(lv_event_t * e);
static void ui_event_Screen8_NoPowerSave_clicked(lv_event_t * e);
static void ui_event_Screen8_PowerSave_clicked(lv_event_t * e);
static void ui_event_Screen8_Back_clicked(lv_event_t * e);
static void show_token_refresh_dialog(void);
static void token_refresh_dialog_try_again(lv_event_t * e);
static void token_refresh_dialog_forget(lv_event_t * e);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
static void show_clock_setup_dialog(void);
static void clock_setup_dialog_set_clock(lv_event_t * e);
static void clock_setup_dialog_later(lv_event_t * e);
static esp_err_t apply_chronodot_local_to_system(uint8_t year, uint8_t month, uint8_t day,
                                                 uint8_t hour, uint8_t minute, uint8_t second);
static void timezone_screen_create(void);
static void ui_event_Screen2_Timezone_clicked(lv_event_t * e);
static void ui_event_Screen1_PrevDay_clicked(lv_event_t * e);
static void ui_event_Screen1_NextDay_clicked(lv_event_t * e);
static lv_obj_t *g_timezone_screen = NULL;
static lv_obj_t *g_timezone_dropdown = NULL;
static lv_obj_t *g_timezone_dst_checkbox = NULL;
// ai-generated-end

// Global variables for deferred event loading
static int g_load_year = 0;
static int g_load_month = 0;
static int g_load_day = 0;
static lv_timer_t *g_event_load_timer = NULL;
static gcal_event_t g_fetched_events[MAX_EVENTS];
static int g_fetched_event_count = 0;
static bool g_fetch_success = false;
static esp_err_t g_fetch_error = ESP_OK;
static bool g_event_fetch_in_progress = false;
static lv_timer_t *g_retry_timer = NULL;
static int g_retry_count = 0;
static const int MAX_RETRIES = 10;

// Global variable for token refresh dialog
static lv_obj_t *g_token_refresh_dialog = NULL;

// Global variables for calendar checkbox population
static gcal_calendar_t g_populate_calendars[MAX_CALENDARS];
static int g_populate_calendar_count = 0;
static bool g_populate_calendars_ready = false;
static lv_timer_t *g_populate_calendars_timer = NULL;

// Global variables for month-view event chips
static gcal_month_event_t g_month_events[MAX_MONTH_EVENTS];
static int g_month_event_count = 0;
static bool g_month_fetch_in_progress = false;
static int g_month_load_year = 0;
static int g_month_load_month = 0;
static int g_loaded_year = 0;
static int g_loaded_month = 0;
static lv_color_t g_calendar_colors[MAX_CALENDARS];
static int g_calendar_color_count = 0;

// Clear calendar NVS namespace (called when OAuth is set up with new email)
static void clear_calendar_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(CALENDAR_NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err == ESP_OK) {
        nvs_erase_all(nvs_handle);
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
        ESP_LOGI(MAIN_TAG, "Cleared calendar NVS namespace");
    } else {
        ESP_LOGI(MAIN_TAG, "No calendar NVS namespace to clear");
    }
}

// Save calendar selections to NVS
static void save_calendar_selections_to_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(CALENDAR_NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(MAIN_TAG, "Failed to open NVS namespace: %s", esp_err_to_name(err));
        return;
    }

    // Build a bitmask of selected calendars
    uint32_t selection_mask = 0;
    for (int i = 0; i < g_calendar_checkbox_count && i < 32; i++) {
        if (lv_obj_has_state(g_calendar_checkboxes[i].checkbox, LV_STATE_CHECKED)) {
            selection_mask |= (1 << i);
        }
    }

    err = nvs_set_u32(nvs_handle, CALENDAR_NVS_KEY, selection_mask);
    if (err != ESP_OK) {
        ESP_LOGE(MAIN_TAG, "Failed to save calendar selections: %s", esp_err_to_name(err));
    } else {
        nvs_commit(nvs_handle);
        ESP_LOGI(MAIN_TAG, "Saved calendar selections: 0x%08lx", selection_mask);
    }

    nvs_close(nvs_handle);
}

// Load calendar selections from NVS
static void load_calendar_selections_from_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(CALENDAR_NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGI(MAIN_TAG, "No saved calendar selections found (first run)");
        return;
    }

    uint32_t selection_mask = 0;
    err = nvs_get_u32(nvs_handle, CALENDAR_NVS_KEY, &selection_mask);
    if (err == ESP_OK) {
        ESP_LOGI(MAIN_TAG, "Loaded calendar selections: 0x%08lx", selection_mask);
        for (int i = 0; i < g_calendar_checkbox_count && i < 32; i++) {
            if (selection_mask & (1 << i)) {
                lv_obj_add_state(g_calendar_checkboxes[i].checkbox, LV_STATE_CHECKED);
            } else {
                lv_obj_clear_state(g_calendar_checkboxes[i].checkbox, LV_STATE_CHECKED);
            }
        }
    }

    nvs_close(nvs_handle);
}

// Checkbox value changed event handler
static void ui_event_CalendarCheckbox_changed(lv_event_t * e)
{
    save_calendar_selections_to_nvs();
    
    // Update gcal_api selected calendars - defer to avoid HTTP in LVGL context
    // The calendar selection is stored in the gcal_api component
    // We'll update it when events are fetched, not immediately on checkbox change
    ESP_LOGI(MAIN_TAG, "Calendar checkbox changed, selection saved to NVS");
}

// FreeRTOS task to fetch calendars for checkbox population
static void calendar_populate_fetch_task(void *pvParameters)
{
    ESP_LOGI(MAIN_TAG, "Fetching calendars for checkbox population (task context)");
    
    esp_err_t err = gcal_api_fetch_calendars(g_populate_calendars, MAX_CALENDARS, &g_populate_calendar_count);
    g_populate_calendars_ready = (err == ESP_OK);
    
    if (!g_populate_calendars_ready) {
        ESP_LOGE(MAIN_TAG, "Failed to fetch calendars for population: %s", esp_err_to_name(err));
        // Show token refresh dialog if the error is related to authentication
        if (err == ESP_ERR_NOT_SUPPORTED) {
            show_token_refresh_dialog();
        }
    } else {
        ESP_LOGI(MAIN_TAG, "Fetched %d calendars for population", g_populate_calendar_count);
    }
    
    // Schedule LVGL timer to update UI
    if (g_populate_calendars_timer) {
        lv_timer_reset(g_populate_calendars_timer);
    } else {
        g_populate_calendars_timer = lv_timer_create(populate_calendar_checkboxes_ui_cb, 100, NULL);
    }
    
    vTaskDelete(NULL);
}

// LVGL timer callback to populate checkboxes with fetched calendars (LVGL task context only)
static void populate_calendar_checkboxes_ui_cb(lv_timer_t * timer)
{
    ESP_LOGI(MAIN_TAG, "Populating calendar checkboxes UI (LVGL context)");
    
    // Show checkbox container (loading label removed in SquareLine export)
    lv_obj_clear_flag(ui_CalendarCheckboxContainer, LV_OBJ_FLAG_HIDDEN);
    
    if (!g_populate_calendars_ready) {
        lv_obj_t *label = lv_label_create(ui_CalendarCheckboxContainer);
        lv_label_set_text(label, "Failed to load calendars");
    } else {
        // Clear existing checkboxes
        lv_obj_clean(ui_CalendarCheckboxContainer);
        g_calendar_checkbox_count = 0;

        ESP_LOGI(MAIN_TAG, "Populating %d calendar checkboxes", g_populate_calendar_count);

        // Create checkbox for each calendar
        for (int i = 0; i < g_populate_calendar_count; i++) {
            // Don't skip any calendars - show all so user can select primary calendar
            // Imported calendars can still be selected if user wants them

            lv_obj_t *row = lv_obj_create(ui_CalendarCheckboxContainer);
            lv_obj_remove_style_all(row);
            lv_obj_set_width(row, LV_PCT(100));
            lv_obj_set_height(row, LV_SIZE_CONTENT);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_all(row, 5, 0);
            lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t *checkbox = lv_checkbox_create(row);
            lv_obj_set_width(checkbox, LV_SIZE_CONTENT);
            lv_obj_set_height(checkbox, LV_SIZE_CONTENT);
            lv_checkbox_set_text(checkbox, g_populate_calendars[i].name);
            
            // Store checkbox and calendar ID
            g_calendar_checkboxes[g_calendar_checkbox_count].checkbox = checkbox;
            strncpy(g_calendar_checkboxes[g_calendar_checkbox_count].calendar_id, g_populate_calendars[i].id, sizeof(g_calendar_checkboxes[g_calendar_checkbox_count].calendar_id) - 1);
            g_calendar_checkboxes[g_calendar_checkbox_count].calendar_id[sizeof(g_calendar_checkboxes[g_calendar_checkbox_count].calendar_id) - 1] = '\0';
            
            // Set initial state based on calendar selection
            if (g_populate_calendars[i].selected) {
                lv_obj_add_state(checkbox, LV_STATE_CHECKED);
            }
            
            // Add event handler
            lv_obj_add_event_cb(checkbox, ui_event_CalendarCheckbox_changed, LV_EVENT_VALUE_CHANGED, NULL);
            
            g_calendar_checkbox_count++;
        }

        // Load saved selections from NVS
        load_calendar_selections_from_nvs();
    }
    
    // Delete the timer after execution
    if (g_populate_calendars_timer) {
        lv_timer_del(g_populate_calendars_timer);
        g_populate_calendars_timer = NULL;
    }
}

// Populate calendar checkboxes
static void populate_calendar_checkboxes(void)
{
    ESP_LOGI(MAIN_TAG, "Scheduling calendar fetch for checkbox population");
    
    // Create FreeRTOS task to fetch calendars (HTTP requests must not be in LVGL context)
    xTaskCreate(calendar_populate_fetch_task, "cal_populate", 8192, NULL, 5, NULL);
}

// Field editor context for Screen4
typedef struct {
    lv_obj_t *previous_screen;
    lv_obj_t *target_textarea;
    char *field_name;
    bool is_numeric;
} field_editor_context_t;

static field_editor_context_t g_field_context;
static bool g_is_am = true; // AM/PM state for Screen5

// Selected date for calendar events
// Global variable to track calendar's current month/year
static lv_calendar_date_t g_calendar_showed_date = {2026, 6, 1};

// Task handle for calendar initialization
static TaskHandle_t gcal_init_task_handle = NULL;

// Forward declaration
static void wifi_scan_complete_callback(wifi_network_t *networks, int count);
static void load_events_for_date(int year, int month, int day);
static void token_refresh_success_callback(void);

// Calendar initialization task - runs in safe context outside LVGL lock
static void gcal_init_task(void *pvParameters)
{
    ESP_LOGI(MAIN_TAG, "Starting calendar initialization task");
    
    // Wait for WiFi to be connected with IP address
    int retry_count = 0;
    while (!wifi_has_ip() && retry_count < 60) {
        ESP_LOGD(MAIN_TAG, "Waiting for WiFi IP address...");
        vTaskDelay(pdMS_TO_TICKS(1000));
        retry_count++;
    }
    
    if (!wifi_has_ip()) {
        ESP_LOGE(MAIN_TAG, "WiFi IP not assigned, skipping calendar initialization");
        gcal_init_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }
    
    ESP_LOGI(MAIN_TAG, "WiFi IP assigned, proceeding with calendar initialization");
    
    // First, fetch and select the primary calendar
    gcal_calendar_t calendars[MAX_CALENDARS];
    int calendar_count = 0;
    esp_err_t err;
    int init_retry_count = 0;
    const int max_init_retries = 3;
    
    // Retry calendar fetch on network errors
    do {
        err = gcal_api_fetch_calendars(calendars, MAX_CALENDARS, &calendar_count);
        
        if (err == ESP_ERR_TIMEOUT || err == ESP_ERR_NO_MEM) {
            init_retry_count++;
            if (init_retry_count <= max_init_retries) {
                ESP_LOGW(MAIN_TAG, "Network error during calendar fetch, retrying (%d/%d)...", 
                         init_retry_count, max_init_retries);
                vTaskDelay(pdMS_TO_TICKS(2000)); // Wait 2 seconds before retry
                continue;
            }
        }
        break;
    } while (init_retry_count <= max_init_retries);
    
    if (err == ESP_ERR_NOT_SUPPORTED) {
        // Token refresh failed due to auth issue, show dialog
        show_token_refresh_dialog();
        gcal_init_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }
    
    if (err == ESP_OK && calendar_count > 0) {
        ESP_LOGI(MAIN_TAG, "Fetched %d calendars", calendar_count);
        
        // Load calendar selections from NVS
        nvs_handle_t nvs_handle;
        uint32_t selection_mask = 0;
        bool has_saved_selections = false;
        
        esp_err_t nvs_err = nvs_open(CALENDAR_NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
        if (nvs_err == ESP_OK) {
            nvs_err = nvs_get_u32(nvs_handle, CALENDAR_NVS_KEY, &selection_mask);
            if (nvs_err == ESP_OK) {
                has_saved_selections = true;
                ESP_LOGI(MAIN_TAG, "Loaded calendar selections from NVS: 0x%08lx", selection_mask);
            }
            nvs_close(nvs_handle);
        }
        
        // Apply selections to calendars
        if (has_saved_selections) {
            // Use saved selections from NVS
            for (int i = 0; i < calendar_count && i < 32; i++) {
                calendars[i].selected = (selection_mask & (1 << i)) != 0;
                if (calendars[i].selected) {
                    ESP_LOGI(MAIN_TAG, "Selected calendar from NVS: %s", calendars[i].name);
                }
            }
        } else {
            // No saved selections - select all non-imported calendars as default
            ESP_LOGI(MAIN_TAG, "No saved selections, selecting all non-imported calendars");
            for (int i = 0; i < calendar_count; i++) {
                // Skip imported calendars (they have @import.calendar.google.com in ID)
                if (strstr(calendars[i].id, "@import.calendar.google.com") != NULL) {
                    calendars[i].selected = false;
                } else {
                    calendars[i].selected = true;
                    ESP_LOGI(MAIN_TAG, "Selected default calendar: %s", calendars[i].name);
                }
            }
        }
        
        // Set selected calendars
        gcal_api_set_selected_calendars(calendars, calendar_count);
        store_calendar_colors(calendars, calendar_count);
        
        // Load events for current day using LVGL timer for thread safety
        uint8_t year, month, day, hour, minute, second;
        if (chronodot_get_time(&year, &month, &day, &hour, &minute, &second) == ESP_OK) {
            // Convert 2-digit year to 4-digit (assuming 2000s)
            int full_year = 2000 + year;
            load_events_for_date(full_year, month, day);
        } else {
            ESP_LOGE(MAIN_TAG, "Failed to get current time from Chronodot for loading events");
        }
        
        // Note: load_month_events is now called from event_load_timer_cb to avoid concurrent SSL connections
    } else {
        ESP_LOGE(MAIN_TAG, "Failed to fetch calendars: %s", esp_err_to_name(err));
    }
    
    ESP_LOGI(MAIN_TAG, "Calendar initialization task complete");
    gcal_init_task_handle = NULL;
    vTaskDelete(NULL);
}

// Helper function to convert 24-hour to 12-hour format
static void convert_24h_to_12h(uint8_t hour_24h, uint8_t *hour_12h, bool *is_am)
{
    if (hour_24h == 0) {
        *hour_12h = 12;
        *is_am = true;
    } else if (hour_24h < 12) {
        *hour_12h = hour_24h;
        *is_am = true;
    } else if (hour_24h == 12) {
        *hour_12h = 12;
        *is_am = false;
    } else {
        *hour_12h = hour_24h - 12;
        *is_am = false;
    }
}

// Update Screen1 time and calendar from Chronodot
static void update_screen1_from_chronodot(void)
{
    uint8_t year, month, day, hour, minute, second;
    
    esp_err_t err = chronodot_get_time(&year, &month, &day, &hour, &minute, &second);
    if (err != ESP_OK) {
        ESP_LOGE(MAIN_TAG, "Failed to read time from Chronodot");
        return;
    }
    
    // Validate date values (Chronodot may return garbage if not initialized)
    if (month < 1 || month > 12 || day < 1 || day > 31 || year > 99) {
        ESP_LOGW(MAIN_TAG, "Invalid date from Chronodot: %02d/%02d/%02d", month, day, year);
        return;
    }
    
    if (lvgl_port_lock(-1)) {
        // Update time label (12-hour format with AM/PM)
        uint8_t hour_12h;
        bool is_am;
        convert_24h_to_12h(hour, &hour_12h, &is_am);
        
        char time_str[32];
        snprintf(time_str, sizeof(time_str), "%02d:%02d %s", hour_12h, minute, is_am ? "AM" : "PM");
        lv_label_set_text(ui_Label19, time_str);
        
        // Update calendar to highlight today, but don't change the showed date (allows month navigation)
        lv_calendar_set_today_date(ui_Calendar3, 2000 + year, month, day);
        
        lvgl_port_unlock();
    }
}

// Populate Screen5 fields from Chronodot
static void populate_screen5_from_chronodot(void)
{
    uint8_t year, month, day, hour, minute, second;
    
    esp_err_t err = chronodot_get_time(&year, &month, &day, &hour, &minute, &second);
    if (err != ESP_OK) {
        ESP_LOGE(MAIN_TAG, "Failed to read time from Chronodot");
        return;
    }
    
    // Validate date values (Chronodot may return garbage if not initialized)
    if (month < 1 || month > 12 || day < 1 || day > 31 || year > 99) {
        ESP_LOGW(MAIN_TAG, "Invalid date from Chronodot: %02d/%02d/%02d", month, day, year);
        return;
    }
    
    if (lvgl_port_lock(-1)) {
        // Convert to 12-hour format for display
        uint8_t hour_12h;
        bool is_am;
        convert_24h_to_12h(hour, &hour_12h, &is_am);
        
        // Update AM/PM button state
        g_is_am = is_am;
        lv_label_set_text(ui_Label7, is_am ? "AM" : "PM");
        
        // Fill text areas
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", month);
        lv_textarea_set_text(ui_TextArea5, buf);
        
        snprintf(buf, sizeof(buf), "%d", day);
        lv_textarea_set_text(ui_TextArea6, buf);
        
        snprintf(buf, sizeof(buf), "%d", 2000 + year);
        lv_textarea_set_text(ui_TextArea7, buf);
        
        snprintf(buf, sizeof(buf), "%d", hour_12h);
        lv_textarea_set_text(ui_TextArea4, buf);
        
        snprintf(buf, sizeof(buf), "%d", minute);
        lv_textarea_set_text(ui_TextArea1, buf);
        
        snprintf(buf, sizeof(buf), "%d", second);
        lv_textarea_set_text(ui_TextArea3, buf);
        
        lvgl_port_unlock();
    }
}

// Timer callback for periodic Chronodot updates
// Only reads I2C when minute actually changes to minimize contention with GT911 on same I2C bus
static void chronodot_update_timer_callback(void* arg)
{
    static uint8_t last_minute = 0xFF;
    
    uint8_t year, month, day, hour, minute, second;
    if (chronodot_get_time(&year, &month, &day, &hour, &minute, &second) != ESP_OK) {
        return;
    }
    
    // Only update UI when the minute changes - avoids unnecessary LVGL lock + I2C
    if (minute == last_minute) {
        return;
    }
    last_minute = minute;

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (chronodot_clock_is_set()) {
        apply_chronodot_local_to_system(year, month, day, hour, minute, second);
    }
// ai-generated-end
    
    if (lvgl_port_lock(10)) {
        lv_obj_t *current_screen = lv_scr_act();
        if (current_screen == ui_Screen1) {
            // Update UI directly with already-read data - avoids second I2C read
            uint8_t hour_12h;
            bool is_am;
            convert_24h_to_12h(hour, &hour_12h, &is_am);
            char time_str[32];
            snprintf(time_str, sizeof(time_str), "%02d:%02d %s", hour_12h, minute, is_am ? "AM" : "PM");
            lv_label_set_text(ui_Label19, time_str);
        }
        lvgl_port_unlock();
    }
}


// WiFi scan completion callback
static void wifi_scan_complete_callback(wifi_network_t *networks, int count)
{
    ESP_LOGI(MAIN_TAG, "Scan complete: %d networks found", count);
    
    if (lvgl_port_lock(-1)) {
        // Update Screen3's dropdown (ui_Dropdown2 is now in Screen3)
        if (ui_Screen3 && ui_Dropdown2) {
            lv_dropdown_clear_options(ui_Dropdown2);
            
            if (count == 0) {
                lv_dropdown_add_option(ui_Dropdown2, "No networks found", LV_DROPDOWN_POS_LAST);
            } else {
                for (int i = 0; i < count; i++) {
                    char option[64];
                    snprintf(option, sizeof(option), "%s (%ddBm)", networks[i].ssid, networks[i].rssi);
                    lv_dropdown_add_option(ui_Dropdown2, option, LV_DROPDOWN_POS_LAST);
                }
            }
        }
        lvgl_port_unlock();
    }
}

// Token refresh success callback - start calendar initialization after successful refresh
static void token_refresh_success_callback(void)
{
    ESP_LOGI(MAIN_TAG, "Token refresh succeeded, starting calendar initialization");
    if (gcal_init_task_handle == NULL) {
        xTaskCreate(gcal_init_task, "gcal_init", 16384, NULL, 5, &gcal_init_task_handle);
    }
}

// Event handler for Screen1 Settings button
static void ui_event_Screen1_Settings_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Settings button clicked");
    lv_scr_load(ui_Screen2);
}

// LVGL timer callback to update UI with fetched events (LVGL task context only)
static void event_load_timer_cb(lv_timer_t * timer)
{
    ESP_LOGI(MAIN_TAG, "Updating UI for %04d-%02d-%02d (LVGL context)", g_load_year, g_load_month, g_load_day);
    
    // Update day panel title
    char title_str[64];
    snprintf(title_str, sizeof(title_str), "%04d-%02d-%02d Events", g_load_year, g_load_month, g_load_day);
    lv_label_set_text(ui_CalendarDayPanelTitle, title_str);
    
    if (g_fetch_success) {
        ESP_LOGI(MAIN_TAG, "Displaying %d events", g_fetched_event_count);
        
        // Check if UI objects are valid
        if (!ui_CenteringFlexLayout) {
            ESP_LOGE(MAIN_TAG, "ui_CenteringFlexLayout is NULL - cannot display events");
            return;
        }
        
        // Clear existing event entries from CenteringFlexLayout (not CalendarDayPanel)
        // CalendarDayPanel contains CenteringFlexLayout which contains the event entries
        lv_obj_clean(ui_CenteringFlexLayout);
        
        // Load month-wide events for the calendar chip labels (after event fetch to avoid concurrent SSL connections)
        load_month_events(g_calendar_showed_date.year, g_calendar_showed_date.month);
        // Unhide CenteringFlexLayout to show events
        lv_obj_clear_flag(ui_CenteringFlexLayout, LV_OBJ_FLAG_HIDDEN);
        ESP_LOGI(MAIN_TAG, "Cleared and unhidden CenteringFlexLayout");
        
        // Add event entries using EntryTemplate structure
        for (int i = 0; i < g_fetched_event_count; i++) {
            ESP_LOGI(MAIN_TAG, "Event %d: title='%s', location='%s', description='%s'", 
                     i, g_fetched_events[i].title, g_fetched_events[i].location, g_fetched_events[i].description);
            
            // Clone the EntryTemplate structure for this event
            // Structure: EntryTemplate -> EntryTitle, EntryTextContainer -> EntryText
            lv_obj_t *entry = lv_obj_create(ui_CenteringFlexLayout);
            lv_obj_remove_style_all(entry);
            lv_obj_set_width(entry, 460);
            lv_obj_set_height(entry, LV_SIZE_CONTENT);
            lv_obj_set_flex_flow(entry, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(entry, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
            lv_obj_clear_flag(entry, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            
            // Convert 24-hour time to 12-hour format
            uint8_t start_hour_12h, end_hour_12h;
            bool start_is_am, end_is_am;
            convert_24h_to_12h(g_fetched_events[i].start_hour, &start_hour_12h, &start_is_am);
            convert_24h_to_12h(g_fetched_events[i].end_hour, &end_hour_12h, &end_is_am);
            
            // EntryTitle label (time with AM/PM + event title) - underlined
            lv_obj_t *entry_title = lv_label_create(entry);
            lv_obj_set_width(entry_title, LV_SIZE_CONTENT);
            lv_obj_set_height(entry_title, LV_SIZE_CONTENT);
            lv_obj_set_align(entry_title, LV_ALIGN_CENTER);
            lv_obj_set_flex_flow(entry_title, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(entry_title, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
            lv_obj_set_style_text_decor(entry_title, LV_TEXT_DECOR_UNDERLINE, LV_PART_MAIN | LV_STATE_DEFAULT);
            
            char time_str[200];
            if (g_fetched_events[i].is_all_day) {
                snprintf(time_str, sizeof(time_str), "All day %s", g_fetched_events[i].title);
            } else {
                snprintf(time_str, sizeof(time_str), "%d:%02d %s - %d:%02d %s %s", 
                         start_hour_12h, g_fetched_events[i].start_minute, start_is_am ? "AM" : "PM",
                         end_hour_12h, g_fetched_events[i].end_minute, end_is_am ? "AM" : "PM",
                         g_fetched_events[i].title);
            }
            lv_label_set_text(entry_title, time_str);
            
            // EntryTextContainer
            lv_obj_t *entry_text_container = lv_obj_create(entry);
            lv_obj_remove_style_all(entry_text_container);
            lv_obj_set_width(entry_text_container, 469);
            lv_obj_set_height(entry_text_container, LV_SIZE_CONTENT);
            lv_obj_set_align(entry_text_container, LV_ALIGN_CENTER);
            lv_obj_clear_flag(entry_text_container, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_style_pad_left(entry_text_container, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_right(entry_text_container, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_top(entry_text_container, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_bottom(entry_text_container, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            
            // EntryText label (location + description)
            lv_obj_t *entry_text = lv_label_create(entry_text_container);
            lv_obj_set_width(entry_text, 460);
            lv_obj_set_height(entry_text, LV_SIZE_CONTENT);
            lv_obj_set_align(entry_text, LV_ALIGN_CENTER);
            lv_obj_set_style_text_align(entry_text, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_left(entry_text, 20, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_right(entry_text, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_top(entry_text, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_bottom(entry_text, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_label_set_long_mode(entry_text, LV_LABEL_LONG_WRAP);
            
            // Format as "[ADDRESS] [    DESCRIPTION]"
            char desc_str[MAX_EVENT_LOCATION_LEN + MAX_EVENT_DESC_LEN + 10];
            desc_str[0] = '\0'; // Initialize buffer
            
            bool has_location = strlen(g_fetched_events[i].location) > 0;
            bool has_description = strlen(g_fetched_events[i].description) > 0;
            
            if (has_location && has_description) {
                snprintf(desc_str, sizeof(desc_str), "%s    %s", 
                         g_fetched_events[i].location, 
                         g_fetched_events[i].description);
            } else if (has_location) {
                snprintf(desc_str, sizeof(desc_str), "%s", g_fetched_events[i].location);
            } else if (has_description) {
                snprintf(desc_str, sizeof(desc_str), "%s", g_fetched_events[i].description);
            }
            // If both are empty, desc_str remains empty (won't display anything)
            
            lv_label_set_text(entry_text, desc_str);
        }
        
        if (g_fetched_event_count == 0) {
            lv_obj_t *no_events_label = lv_label_create(ui_CenteringFlexLayout);
            lv_label_set_text(no_events_label, "No events for this day");
            lv_obj_set_style_text_font(no_events_label, &lv_font_montserrat_16, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    } else {
        ESP_LOGE(MAIN_TAG, "Failed to fetch events, showing error");
        
        // Check if it's a network-related error (connection or timeout)
        bool is_network_error = (g_fetch_error == ESP_ERR_TIMEOUT || g_fetch_error == ESP_ERR_NO_MEM);
        
        if (is_network_error) {
            // Show retry status
            char error_msg[128];
            if (g_retry_timer) {
                snprintf(error_msg, sizeof(error_msg), "Retrying... (%d/%d)", g_retry_count, MAX_RETRIES);
            } else {
                snprintf(error_msg, sizeof(error_msg), "Network error - will retry");
            }
            
            lv_label_set_text(ui_CalendarDayPanelTitle, "Events unavailable");
            lv_obj_clean(ui_CalendarDayPanel);
            lv_obj_t *error_label = lv_label_create(ui_CalendarDayPanel);
            lv_label_set_text(error_label, error_msg);
            lv_obj_set_style_text_font(error_label, &lv_font_montserrat_16, LV_PART_MAIN | LV_STATE_DEFAULT);
        } else {
            lv_label_set_text(ui_CalendarDayPanelTitle, "Error loading events");
            lv_obj_clean(ui_CalendarDayPanel);
            lv_obj_t *error_label = lv_label_create(ui_CalendarDayPanel);
            lv_label_set_text(error_label, esp_err_to_name(g_fetch_error));
            lv_obj_set_style_text_font(error_label, &lv_font_montserrat_16, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    }
    
    // Delete the timer after execution
    if (g_event_load_timer) {
        lv_timer_del(g_event_load_timer);
        g_event_load_timer = NULL;
    }
}

// Retry timer callback - checks WiFi and retries failed fetches
static void retry_timer_cb(lv_timer_t *timer)
{
    // Only retry if we're on the calendar screen (Screen1)
    lv_obj_t *current_screen = lv_scr_act();
    if (current_screen != ui_Screen1) {
        ESP_LOGI(MAIN_TAG, "Not on calendar screen, stopping retry timer");
        lv_timer_del(g_retry_timer);
        g_retry_timer = NULL;
        g_retry_count = 0;
        return;
    }
    
    // Check if WiFi is connected
    if (!wifi_is_connected() || !wifi_has_ip()) {
        ESP_LOGW(MAIN_TAG, "WiFi not connected, waiting for retry...");
        return; // Wait for next timer tick
    }
    
    // Check retry count
    if (g_retry_count >= MAX_RETRIES) {
        ESP_LOGE(MAIN_TAG, "Max retries (%d) exceeded, giving up", MAX_RETRIES);
        lv_timer_del(g_retry_timer);
        g_retry_timer = NULL;
        g_retry_count = 0;
        return;
    }
    
    // Don't retry if another network operation is in progress
    if (g_event_fetch_in_progress || g_month_fetch_in_progress) {
        ESP_LOGW(MAIN_TAG, "Network operation in progress, waiting for retry...");
        return;
    }
    
    g_retry_count++;
    ESP_LOGI(MAIN_TAG, "Retry attempt %d/%d for %04d-%02d-%02d", g_retry_count, MAX_RETRIES, g_load_year, g_load_month, g_load_day);
    
    // Restart the event fetch
    g_event_fetch_in_progress = true;
    xTaskCreate(event_fetch_task, "event_fetch", 16384, NULL, 5, NULL);
}

// FreeRTOS task to fetch events (separate from LVGL context)
static void event_fetch_task(void *pvParameters)
{
    ESP_LOGI(MAIN_TAG, "Fetching events for %04d-%02d-%02d (task context)", g_load_year, g_load_month, g_load_day);
    
    // Reload calendar selections from NVS and update gcal_api
    // This ensures the latest selections from the UI are used
    gcal_calendar_t calendars[MAX_CALENDARS];
    int calendar_count = 0;
    esp_err_t err = gcal_api_fetch_calendars(calendars, MAX_CALENDARS, &calendar_count);
    
    if (err == ESP_OK && calendar_count > 0) {
        // Load calendar selections from NVS
        nvs_handle_t nvs_handle;
        uint32_t selection_mask = 0;
        
        esp_err_t nvs_err = nvs_open(CALENDAR_NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
        if (nvs_err == ESP_OK) {
            nvs_err = nvs_get_u32(nvs_handle, CALENDAR_NVS_KEY, &selection_mask);
            nvs_close(nvs_handle);
        }
        
        // Apply selections to calendars
        for (int i = 0; i < calendar_count && i < 32; i++) {
            calendars[i].selected = (selection_mask & (1 << i)) != 0;
        }
        
        // Update gcal_api with the new selections
        gcal_api_set_selected_calendars(calendars, calendar_count);
        ESP_LOGI(MAIN_TAG, "Updated gcal_api with %d selected calendars (mask: 0x%08lx)", calendar_count, selection_mask);
    }
    
    // Fetch events for selected date
    char date_str[32];
    snprintf(date_str, sizeof(date_str), "%04d-%02d-%02d", g_load_year, g_load_month, g_load_day);
    
    // Clear the events array to prevent lingering data from previous fetches
    memset(g_fetched_events, 0, sizeof(g_fetched_events));
    g_fetched_event_count = 0;
    
    err = gcal_api_fetch_events(date_str, g_fetched_events, MAX_EVENTS, &g_fetched_event_count);
    g_fetch_success = (err == ESP_OK);
    g_fetch_error = err;
    
    if (!g_fetch_success) {
        ESP_LOGE(MAIN_TAG, "Failed to fetch events: %s", esp_err_to_name(err));
        
        // Check if this is a network error that should trigger retry
        bool is_network_error = (err == ESP_ERR_TIMEOUT || err == ESP_ERR_NO_MEM);
        
        if (is_network_error && g_retry_count < MAX_RETRIES) {
            ESP_LOGW(MAIN_TAG, "Network error detected, scheduling retry");
            
            // Start retry timer if not already running
            if (!g_retry_timer) {
                g_retry_timer = lv_timer_create(retry_timer_cb, 5000, NULL); // Retry every 5 seconds
            }
        }
    } else {
        ESP_LOGI(MAIN_TAG, "Fetched %d events", g_fetched_event_count);
        
        // Success - stop retry timer
        if (g_retry_timer) {
            lv_timer_del(g_retry_timer);
            g_retry_timer = NULL;
        }
        g_retry_count = 0;
    }
    
    // Schedule LVGL timer to update UI
    if (g_event_load_timer) {
        lv_timer_reset(g_event_load_timer);
    } else {
        g_event_load_timer = lv_timer_create(event_load_timer_cb, 100, NULL);
    }
    
    // Clear the in-progress flag to allow new fetches
    g_event_fetch_in_progress = false;
    
    vTaskDelete(NULL);
}

// Function to load and display events for a specific date (called from any context)
static void load_events_for_date(int year, int month, int day)
{
    ESP_LOGI(MAIN_TAG, "Scheduling event fetch for %04d-%02d-%02d", year, month, day);
    
    // Rate limit: don't start a new fetch if one is already in progress
    if (g_event_fetch_in_progress) {
        ESP_LOGW(MAIN_TAG, "Event fetch already in progress, skipping request for %04d-%02d-%02d", year, month, day);
        return;
    }
    
    // Store the date globally
    g_load_year = year;
    g_load_month = month;
    g_load_day = day;
    
    // Set flag to indicate fetch is in progress
    g_event_fetch_in_progress = true;
    
    // Create FreeRTOS task to fetch events (HTTP requests must not be in LVGL context)
    // Increased stack size to 16KB to handle calendar reloading + event fetching
    xTaskCreate(event_fetch_task, "event_fetch", 16384, NULL, 5, NULL);
}

// Async callback for calendar highlighting
static void highlight_date_async_cb(void *data)
{
    lv_calendar_date_t *date = (lv_calendar_date_t *)data;
    lv_calendar_set_highlighted_dates(ui_Calendar3, date, 1);
}

// Parse a "#RRGGBB" hex color string into an lv_color_t. Falls back to a default blue on error.
static lv_color_t parse_hex_color(const char *hex)
{
    if (hex && hex[0] == '#' && strlen(hex) >= 7) {
        unsigned int r, g, b;
        if (sscanf(hex + 1, "%02x%02x%02x", &r, &g, &b) == 3) {
            return lv_color_make((uint8_t)r, (uint8_t)g, (uint8_t)b);
        }
    }
    return lv_palette_main(LV_PALETTE_BLUE);
}

// Cache each selected calendar's color, indexed the same way as gcal_api's internal selected-calendars array,
// so gcal_month_event_t.calendar_index can be used directly as an index into g_calendar_colors.
static void store_calendar_colors(const gcal_calendar_t *calendars, int count)
{
    g_calendar_color_count = (count > MAX_CALENDARS) ? MAX_CALENDARS : count;
    for (int i = 0; i < g_calendar_color_count; i++) {
        g_calendar_colors[i] = parse_hex_color(calendars[i].color_hex);
    }
}

// Async callback to redraw the calendar's button matrix once month events are ready (LVGL context only)
static void month_events_ready_cb(void *data)
{
    (void)data;
    ESP_LOGI(MAIN_TAG, "month_events_ready_cb called, invalidating calendar with %d events", g_month_event_count);
    if (ui_Calendar3) {
        lv_obj_t *btnm = lv_calendar_get_btnmatrix(ui_Calendar3);
        if (btnm) {
            lv_obj_invalidate(btnm);
            lv_obj_mark_layout_as_dirty(btnm);
            ESP_LOGI(MAIN_TAG, "Calendar button matrix invalidated and marked dirty");
        } else {
            ESP_LOGE(MAIN_TAG, "Failed to get calendar button matrix");
        }
    } else {
        ESP_LOGE(MAIN_TAG, "ui_Calendar3 is NULL");
    }
}

// FreeRTOS task to fetch month-wide events for the calendar chip labels (separate from LVGL context)
static void month_fetch_task(void *pvParameters)
{
    ESP_LOGI(MAIN_TAG, "Fetching month events for %04d-%02d (task context)", g_month_load_year, g_month_load_month);

    // Note: Calendars are already configured by event_fetch_task, so we don't need to refetch them here
    // This avoids concurrent HTTP requests that cause heap corruption

    esp_err_t err = gcal_api_fetch_month_events(g_month_load_year, g_month_load_month, g_month_events, MAX_MONTH_EVENTS, &g_month_event_count);
    ESP_LOGI(MAIN_TAG, "Fetched %d month events for %04d-%02d", g_month_event_count, g_month_load_year, g_month_load_month);
    
    // Log each event for debugging
    for (int i = 0; i < g_month_event_count; i++) {
        ESP_LOGI(MAIN_TAG, "Month event %d: day=%d, title='%s', cal_idx=%d", 
                 i, g_month_events[i].day, g_month_events[i].title, g_month_events[i].calendar_index);
    }
    
    if (err != ESP_OK) {
        ESP_LOGE(MAIN_TAG, "Failed to fetch month events: %s", esp_err_to_name(err));
        g_month_event_count = 0;
    } else {
        ESP_LOGI(MAIN_TAG, "Fetched %d month events", g_month_event_count);
        // Update loaded month tracking
        g_loaded_year = g_month_load_year;
        g_loaded_month = g_month_load_month;
    }

    g_month_fetch_in_progress = false;

    lv_async_call(month_events_ready_cb, NULL);

    vTaskDelete(NULL);
}

// Schedule a month-wide event fetch for the calendar chip labels (called from any context)
static void load_month_events(int year, int month)
{
    ESP_LOGI(MAIN_TAG, "load_month_events called for %04d-%02d", year, month);
    
    // Skip if already loaded for this month
    if (year == g_loaded_year && month == g_loaded_month && g_month_event_count > 0) {
        ESP_LOGI(MAIN_TAG, "Month events already loaded for %04d-%02d, skipping fetch", year, month);
        return;
    }
    
    if (g_month_fetch_in_progress) {
        ESP_LOGW(MAIN_TAG, "Month event fetch already in progress, skipping request for %04d-%02d", year, month);
        return;
    }

    g_month_load_year = year;
    g_month_load_month = month;
    g_month_fetch_in_progress = true;

    ESP_LOGI(MAIN_TAG, "Creating month_fetch_task for %04d-%02d", year, month);
    BaseType_t ret = xTaskCreate(month_fetch_task, "month_fetch", 8192, NULL, 5, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(MAIN_TAG, "Failed to create month_fetch_task: %d", ret);
        g_month_fetch_in_progress = false;
    }
}

// Cache of the last drawn day cell's untouched rectangle, used to bridge DRAW_PART_BEGIN -> DRAW_PART_END
// (the built-in button matrix drawing shrinks/moves its area between these two events for text centering)
static lv_area_t s_chip_cell_area;
static uint32_t s_chip_cell_id = UINT32_MAX;

// Cache the untouched cell rectangle for the day cell about to be drawn
static void calendar_chip_draw_part_begin_cb(lv_event_t *e)
{
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
    if (dsc == NULL || dsc->part != LV_PART_ITEMS || dsc->id < 7) {
        return;
    }
    s_chip_cell_area = *dsc->draw_area;
    s_chip_cell_id = dsc->id;
}

// Draw up to 2 colored event chips + a "+N" overflow indicator on the bottom of a day cell
static void calendar_chip_draw_part_end_cb(lv_event_t *e)
{
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
    if (dsc == NULL || dsc->part != LV_PART_ITEMS || dsc->id < 7 || dsc->id != s_chip_cell_id) {
        return;
    }

    lv_obj_t *btnm = lv_event_get_target(e);

    // Skip prev/next month padding days (grayed out / disabled)
    if (lv_btnmatrix_has_btn_ctrl(btnm, dsc->id, LV_BTNMATRIX_CTRL_DISABLED)) {
        return;
    }

    const char *txt = lv_btnmatrix_get_btn_text(btnm, dsc->id);
    if (!txt) {
        return;
    }
    int day = atoi(txt);
    if (day < 1 || day > 31) {
        return;
    }

    ESP_LOGI(MAIN_TAG, "Chip draw callback: day=%d, total_month_events=%d", day, g_month_event_count);

    // Collect matching event indices for this day
    int matches[8];
    int match_count = 0;
    for (int i = 0; i < g_month_event_count; i++) {
        if (g_month_events[i].day == day) {
            if (match_count < 8) {
                matches[match_count] = i;
            }
            match_count++;
        }
    }
    
    ESP_LOGI(MAIN_TAG, "Chip draw callback: day=%d, match_count=%d", day, match_count);
    
    if (match_count == 0) {
        return;
    }

    const lv_area_t cell = s_chip_cell_area;

    const lv_coord_t chip_h = 11;
    const lv_coord_t chip_gap = 1;
    const int max_visible = 2;
    int visible = (match_count < max_visible) ? match_count : max_visible;
    bool overflow = match_count > max_visible;
    int chip_rows = overflow ? (visible - 1) : visible;

    lv_draw_label_dsc_t label_dsc;
    lv_draw_label_dsc_init(&label_dsc);
    label_dsc.font = &lv_font_montserrat_8;
    label_dsc.color = lv_color_white();

    lv_coord_t y = cell.y2 - chip_gap - chip_h + 1;

    for (int k = 0; k < chip_rows; k++) {
        const gcal_month_event_t *ev = &g_month_events[matches[k]];

        lv_draw_rect_dsc_t rect_dsc;
        lv_draw_rect_dsc_init(&rect_dsc);
        rect_dsc.radius = 2;
        rect_dsc.bg_opa = LV_OPA_COVER;
        rect_dsc.bg_color = (ev->calendar_index < g_calendar_color_count)
            ? g_calendar_colors[ev->calendar_index] : lv_palette_main(LV_PALETTE_BLUE);

        lv_area_t chip_area;
        chip_area.x1 = cell.x1 + 1;
        chip_area.x2 = cell.x2 - 1;
        chip_area.y1 = y;
        chip_area.y2 = y + chip_h - 1;

        lv_draw_rect(dsc->draw_ctx, &rect_dsc, &chip_area);

        char truncated[9];
        strncpy(truncated, ev->title, sizeof(truncated) - 1);
        truncated[sizeof(truncated) - 1] = '\0';

        lv_area_t text_area = chip_area;
        text_area.x1 += 2;
        text_area.x2 -= 1;

        lv_draw_label(dsc->draw_ctx, &label_dsc, &text_area, truncated, NULL);

        y -= (chip_h + chip_gap);
    }

    if (overflow) {
        int remaining = match_count - chip_rows;
        if (remaining > 99) remaining = 99; // Cap to fit in buffer
        char overflow_text[8];
        snprintf(overflow_text, sizeof(overflow_text), "+%d", remaining);

        lv_draw_rect_dsc_t rect_dsc;
        lv_draw_rect_dsc_init(&rect_dsc);
        rect_dsc.radius = 2;
        rect_dsc.bg_opa = LV_OPA_COVER;
        rect_dsc.bg_color = lv_palette_main(LV_PALETTE_GREY);

        lv_area_t chip_area;
        chip_area.x1 = cell.x1 + 1;
        chip_area.x2 = cell.x2 - 1;
        chip_area.y1 = y;
        chip_area.y2 = y + chip_h - 1;

        lv_draw_rect(dsc->draw_ctx, &rect_dsc, &chip_area);

        lv_area_t text_area = chip_area;
        text_area.x1 += 2;
        text_area.x2 -= 1;

        lv_draw_label(dsc->draw_ctx, &label_dsc, &text_area, overflow_text, NULL);
    }
}

// Event handler for calendar header arrow buttons (month navigation)
static void ui_event_CalendarHeader_arrow_clicked(lv_event_t * e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *header = lv_obj_get_parent(btn);
    
    ESP_LOGI(MAIN_TAG, "Arrow button clicked (btn=%p, header=%p)", btn, header);
    
    // Manually track month/year changes
    if (lv_obj_get_child(header, 0) == btn) {
        // Left arrow - previous month
        g_calendar_showed_date.month--;
        if (g_calendar_showed_date.month < 1) {
            g_calendar_showed_date.month = 12;
            g_calendar_showed_date.year--;
        }
        ESP_LOGI(MAIN_TAG, "Previous month: year=%d, month=%d", g_calendar_showed_date.year, g_calendar_showed_date.month);
    } else {
        // Right arrow - next month
        g_calendar_showed_date.month++;
        if (g_calendar_showed_date.month > 12) {
            g_calendar_showed_date.month = 1;
            g_calendar_showed_date.year++;
        }
        ESP_LOGI(MAIN_TAG, "Next month: year=%d, month=%d", g_calendar_showed_date.year, g_calendar_showed_date.month);
    }
    
    // Refresh month-view event chips for the newly shown month
    load_month_events(g_calendar_showed_date.year, g_calendar_showed_date.month);
}

// Event handler for calendar date selection
static void ui_event_Calendar3_value_changed(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *calendar = lv_event_get_target(e);
    
    // Only process VALUE_CHANGED events
    if (code != LV_EVENT_VALUE_CHANGED) {
        return;
    }
    
    // Get the button ID (which day button was tapped)
    uint32_t btn_id = lv_btnmatrix_get_selected_btn(calendar);
    
    if (btn_id == LV_BTNMATRIX_BTN_NONE) {
        // No button selected - nothing to do
        return;
    }
    
    // Button selected - this is date selection
    // Get the button text to extract the day number
    const char *btn_text = lv_btnmatrix_get_btn_text(calendar, btn_id);
    if (btn_text == NULL) {
        return;
    }
    
    // Parse the day number from button text
    int day = atoi(btn_text);
    
    // Validate day is reasonable (1-31)
    if (day < 1 || day > 31) {
        return;
    }
    
    // Load events for the selected date
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    g_calendar_showed_date.day = day;
// ai-generated-end
    load_events_for_date(g_calendar_showed_date.year, g_calendar_showed_date.month, day);
    
    // Highlight the selected date using lv_async_call to avoid LVGL context issues
    static lv_calendar_date_t highlight_date;
    highlight_date.year = g_calendar_showed_date.year;
    highlight_date.month = g_calendar_showed_date.month;
    highlight_date.day = day;
    
    lv_async_call(highlight_date_async_cb, &highlight_date);
}

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
static int calendar_days_in_month(int year, int month)
{
    static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2) {
        bool leap = ((year % 4) == 0 && (year % 100) != 0) || ((year % 400) == 0);
        return leap ? 29 : 28;
    }
    if (month < 1 || month > 12) {
        return 30;
    }
    return days[month];
}

static void calendar_select_date(int year, int month, int day)
{
    bool month_changed = (g_calendar_showed_date.year != year) ||
                         (g_calendar_showed_date.month != month);

    g_calendar_showed_date.year = year;
    g_calendar_showed_date.month = month;
    g_calendar_showed_date.day = day;

    lv_calendar_set_showed_date(ui_Calendar3, year, month);
    if (month_changed) {
        load_month_events(year, month);
    }

    load_events_for_date(year, month, day);

    static lv_calendar_date_t highlight_date;
    highlight_date.year = year;
    highlight_date.month = month;
    highlight_date.day = day;
    lv_async_call(highlight_date_async_cb, &highlight_date);
}

static void ui_event_Screen1_PrevDay_clicked(lv_event_t * e)
{
    int year = g_calendar_showed_date.year;
    int month = g_calendar_showed_date.month;
    int day = g_calendar_showed_date.day;

    day--;
    if (day < 1) {
        month--;
        if (month < 1) {
            month = 12;
            year--;
        }
        day = calendar_days_in_month(year, month);
    }

    ESP_LOGI(MAIN_TAG, "Previous day: %04d-%02d-%02d", year, month, day);
    calendar_select_date(year, month, day);
}

static void ui_event_Screen1_NextDay_clicked(lv_event_t * e)
{
    int year = g_calendar_showed_date.year;
    int month = g_calendar_showed_date.month;
    int day = g_calendar_showed_date.day;

    day++;
    if (day > calendar_days_in_month(year, month)) {
        day = 1;
        month++;
        if (month > 12) {
            month = 1;
            year++;
        }
    }

    ESP_LOGI(MAIN_TAG, "Next day: %04d-%02d-%02d", year, month, day);
    calendar_select_date(year, month, day);
}
// ai-generated-end

// Event handler for Screen2 Back button
static void ui_event_Screen2_Back_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Back button clicked");
    update_screen1_from_chronodot();
    lv_scr_load(ui_Screen1);
}

// Event handler for Screen2 WiFi setup button
static void ui_event_Screen2_WiFi_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "WiFi setup button clicked");
    
    // Clear dropdown options before scanning
    lv_dropdown_set_options(ui_Dropdown2, "");
    
    // Auto-scan for WiFi networks
    wifi_scan_networks(wifi_scan_complete_callback);
    
    lv_scr_load(ui_Screen3);
}

// Event handler for Screen2 Date/Time button
static void ui_event_Screen2_DateTime_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Date/Time button clicked");
    populate_screen5_from_chronodot();
    lv_scr_load(ui_Screen5);
}

// Event handler for Screen2 OAuth button
static void ui_event_Screen2_OAuth_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "OAuth button clicked");
    lv_scr_load(ui_Screen6);
}

// Event handler for Screen2 Calendars button
static void ui_event_Screen2_Calendars_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Calendars button clicked");
    
    // Hide checkbox container initially (loading label removed in SquareLine export)
    lv_obj_add_flag(ui_CalendarCheckboxContainer, LV_OBJ_FLAG_HIDDEN);
    
    // Clear existing checkboxes
    lv_obj_clean(ui_CalendarCheckboxContainer);
    
    populate_calendar_checkboxes();
    lv_scr_load(ui_Screen7);
}

static void ui_event_Screen2_WiFiPower_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "WiFi Power button clicked");
    lv_scr_load(ui_Screen8);
}

static void ui_event_Screen8_NoPowerSave_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "No power save button clicked");
    wifi_set_power_save(false);
    lv_scr_load(ui_Screen1);
}

static void ui_event_Screen8_PowerSave_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Power save button clicked");
    wifi_set_power_save(true);
    lv_scr_load(ui_Screen1);
}

static void ui_event_Screen8_Back_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Screen8 Back button clicked");
    lv_scr_load(ui_Screen1);
}

// Event handler for Screen6 Back button
static void ui_event_Screen6_Back_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Screen6 Back button clicked");
    lv_scr_load(ui_Screen2);
}

static TaskHandle_t oauth_poll_task_handle = NULL;
static char s_device_code[256] = {0};
static int s_oauth_poll_count = 0;
static const int OAUTH_MAX_POLLS = 60; // 5 minutes (60 * 5 seconds)

// FreeRTOS task for OAuth token polling
static void oauth_poll_task(void *arg)
{
    while (1) {
        s_oauth_poll_count++;
        
        if (s_oauth_poll_count > OAUTH_MAX_POLLS) {
            ESP_LOGE(MAIN_TAG, "OAuth polling timeout");
            if (lvgl_port_lock(-1)) {
                lv_label_set_text(ui_OAuthInstructionsLabel, "Authorization timed out. Try again.");
                lv_obj_add_flag(ui_OAuthConnectionCheckLabel, LV_OBJ_FLAG_HIDDEN);
                lvgl_port_unlock();
            }
            break;
        }
        
        ESP_LOGI(MAIN_TAG, "Polling for OAuth token (attempt %d/%d)", s_oauth_poll_count, OAUTH_MAX_POLLS);
        
        char access_token[256] = {0};
        esp_err_t err = gcal_oauth_poll_token(s_device_code, access_token);
        
        if (err == ESP_OK) {
            ESP_LOGI(MAIN_TAG, "OAuth authorization successful!");
            
            if (lvgl_port_lock(-1)) {
                lv_label_set_text(ui_OAuthInstructionsLabel, "Authorization successful! Calendar access granted.");
                lv_obj_add_flag(ui_OAuthConnectionCheckLabel, LV_OBJ_FLAG_HIDDEN);
                // Enable "Select Google Calendars" button
                lv_obj_clear_state(ui_Button15, LV_STATE_DISABLED);
                lvgl_port_unlock();
            }
            
            // Re-enable calendar task
            if (gcal_init_task_handle == NULL) {
                xTaskCreate(gcal_init_task, "gcal_init", 16384, NULL, 5, &gcal_init_task_handle);
            }
            break;
        } else if (err == ESP_ERR_TIMEOUT) {
            ESP_LOGD(MAIN_TAG, "Still waiting for user authorization...");
            if (lvgl_port_lock(-1)) {
                char status_text[128];
                snprintf(status_text, sizeof(status_text), "Waiting for authorization...\nAttempt %d/%d", 
                         s_oauth_poll_count, OAUTH_MAX_POLLS);
                lv_label_set_text(ui_OAuthConnectionCheckLabel, status_text);
                lv_obj_clear_flag(ui_OAuthConnectionCheckLabel, LV_OBJ_FLAG_HIDDEN);
                lvgl_port_unlock();
            }
        } else {
            ESP_LOGE(MAIN_TAG, "OAuth polling error: %s", esp_err_to_name(err));
            if (lvgl_port_lock(-1)) {
                lv_label_set_text(ui_OAuthInstructionsLabel, "Authorization failed. Check logs.");
                lv_obj_add_flag(ui_OAuthConnectionCheckLabel, LV_OBJ_FLAG_HIDDEN);
                lvgl_port_unlock();
            }
            break;
        }
        
        // Wait 5 seconds before next poll
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    
    oauth_poll_task_handle = NULL;
    vTaskDelete(NULL);
}

// Event handler for Screen6 device code OAuth button
static void ui_event_Screen6_DeviceCode_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Device code OAuth button clicked");
    
    // Start OAuth device code flow
    char device_code[256] = {0};
    char verification_url[256] = {0};
    char user_code[16] = {0};
    
    esp_err_t err = gcal_oauth_start_device_flow(device_code, verification_url, user_code);
    if (err == ESP_OK) {
        ESP_LOGI(MAIN_TAG, "Device auth started successfully");
        ESP_LOGI(MAIN_TAG, "User code: %s", user_code);
        ESP_LOGI(MAIN_TAG, "Verification URL: %s", verification_url);
        
        // Store device code for polling
        strncpy(s_device_code, device_code, sizeof(s_device_code) - 1);
        s_oauth_poll_count = 0;
        
        // Display user code and verification URL on instruction label
        if (lvgl_port_lock(-1)) {
            char display_text[512];
            snprintf(display_text, sizeof(display_text), 
                     "Visit:\nhttps://www.google.com/device\n\nEnter code:\n%s", 
                     user_code);
            lv_label_set_text(ui_OAuthInstructionsLabel, display_text);
            lv_obj_clear_flag(ui_OAuthInstructionsLabel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(ui_OAuthConnectionCheckLabel, LV_OBJ_FLAG_HIDDEN);
            lvgl_port_unlock();
        }
        
        // Start polling task
        if (oauth_poll_task_handle == NULL) {
            xTaskCreate(oauth_poll_task, "oauth_poll", 8192, NULL, 5, &oauth_poll_task_handle);
        }
    } else {
        ESP_LOGE(MAIN_TAG, "Failed to start device auth: %s", esp_err_to_name(err));
        if (lvgl_port_lock(-1)) {
            lv_label_set_text(ui_Label21, "Failed to start OAuth. Check WiFi connection.");
            lvgl_port_unlock();
        }
    }
}

// Event handler for Screen6 mobile OAuth button
static void ui_event_Screen6_Mobile_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Mobile OAuth button clicked - not implemented yet");
    // TODO: Implement mobile OAuth flow
}

// Event handler for Screen3 Back button
static void ui_event_Screen3_Back_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Screen3 Back button clicked");
    lv_scr_load(ui_Screen2);
}

// Event handler for Screen5 Back button
static void ui_event_Screen5_Back_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Screen5 Back button clicked");
    lv_scr_load(ui_Screen2);
}

// Event handler for Screen7 Back button
static void ui_event_Screen7_Back_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Screen7 Back button clicked");
    lv_scr_load(ui_Screen1);
    
    // Calendar selections may have changed - refresh the month-view event chips
    load_month_events(g_calendar_showed_date.year, g_calendar_showed_date.month);
}

// Event handler for Screen3 refresh button
static void ui_event_Screen3_Refresh_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Refresh networks button clicked");
    wifi_scan_networks(wifi_scan_complete_callback);
}

// Event handler for Screen3 Next button
static void ui_event_Screen3_Next_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Next button clicked - opening password field editor");
    
    char buf[128];
    lv_dropdown_get_selected_str(ui_Dropdown2, buf, sizeof(buf));
    
    if (strlen(buf) > 0) {
        // Extract SSID from "SSID (-XXdBm)" format
        char ssid[MAX_SSID_LEN] = {0};
        char *paren = strchr(buf, '(');
        if (paren) {
            // Copy everything before the parenthesis
            size_t len = paren - buf;
            if (len > 0 && len < MAX_SSID_LEN) {
                strncpy(ssid, buf, len);
                ssid[len] = '\0';
                // Trim trailing space
                if (len > 0 && ssid[len-1] == ' ') {
                    ssid[len-1] = '\0';
                }
            }
        } else {
            // No parenthesis found, use as-is
            strncpy(ssid, buf, MAX_SSID_LEN - 1);
            ssid[MAX_SSID_LEN - 1] = '\0';
        }
        
        wifi_set_selected_ssid(ssid);
        
        // Open Screen4 as field editor for WiFi password
        g_field_context.previous_screen = ui_Screen3;
        g_field_context.target_textarea = NULL; // No target, just store in variable
        g_field_context.field_name = "WiFi Password";
        g_field_context.is_numeric = false;
        
        lv_scr_load(ui_Screen4);
        
        if (lvgl_port_lock(-1)) {
            lv_label_set_text(ui_Title4, g_field_context.field_name);
            lv_keyboard_set_mode(ui_Keyboard2, LV_KEYBOARD_MODE_TEXT_UPPER);
            lv_textarea_set_text(ui_TextArea2, "");
            lvgl_port_unlock();
        }
    } else {
        ESP_LOGW(MAIN_TAG, "No network selected");
    }
}

// Event handler for Screen4 Save button
static void ui_event_Screen4_Save_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Save button clicked");
    
    if (lvgl_port_lock(-1)) {
        const char *text = lv_textarea_get_text(ui_TextArea2);
        ESP_LOGI(MAIN_TAG, "Saved value: %s", text);
        
        // If there's a target textarea, copy the value
        if (g_field_context.target_textarea) {
            lv_textarea_set_text(g_field_context.target_textarea, text);
        }
        
        lvgl_port_unlock();
    }
    
    // If this is WiFi password entry, connect to WiFi
    if (strcmp(g_field_context.field_name, "WiFi Password") == 0) {
        const char *ssid = wifi_get_selected_ssid();
        if (ssid && strlen(ssid) > 0) {
            if (lvgl_port_lock(-1)) {
                const char *password = lv_textarea_get_text(ui_TextArea2);
                lvgl_port_unlock();
                
                ESP_LOGI(MAIN_TAG, "Connecting to WiFi: %s", ssid);
                wifi_connect(ssid, password);
            }
        }
    }
    
    // Return to previous screen
    lv_scr_load(g_field_context.previous_screen);
}

// Event handler for Screen4 Back button
static void ui_event_Screen4_Back_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Back button clicked");
    lv_scr_load(g_field_context.previous_screen);
}

// Helper to open Screen4 as field editor
static void open_field_editor(lv_obj_t *previous_screen, lv_obj_t *target_textarea, 
                              const char *field_name, bool is_numeric)
{
    g_field_context.previous_screen = previous_screen;
    g_field_context.target_textarea = target_textarea;
    g_field_context.field_name = (char *)field_name;
    g_field_context.is_numeric = is_numeric;
    
    lv_scr_load(ui_Screen4);
    
    if (lvgl_port_lock(-1)) {
        lv_label_set_text(ui_Title4, field_name);
        lv_keyboard_set_mode(ui_Keyboard2, is_numeric ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_UPPER);
        
        // Pre-fill with current value if target exists
        if (target_textarea) {
            const char *current_text = lv_textarea_get_text(target_textarea);
            lv_textarea_set_text(ui_TextArea2, current_text);
        } else {
            lv_textarea_set_text(ui_TextArea2, "");
        }
        
        lvgl_port_unlock();
    }
}

// Event handler for Screen5 text area tap (numeric fields)
static void ui_event_Screen5_NumericField_clicked(lv_event_t * e)
{
    lv_obj_t *target = lv_event_get_target(e);
    const char *label = "";
    
    // Determine which field was tapped
    if (target == ui_TextArea4) label = "Hour";
    else if (target == ui_TextArea1) label = "Minute";
    else if (target == ui_TextArea3) label = "Second";
    else if (target == ui_TextArea5) label = "Month";
    else if (target == ui_TextArea6) label = "Day";
    else if (target == ui_TextArea7) label = "Year";
    
    ESP_LOGI(MAIN_TAG, "Numeric field tapped: %s", label);
    open_field_editor(ui_Screen5, target, label, true);
}

// Event handler for Screen5 text area tap (string fields)
static void ui_event_Screen5_StringField_clicked(lv_event_t * e)
{
    // No longer used - all fields are numeric
}

// Event handler for Screen5 AM/PM toggle
static void ui_event_Screen5_AMPM_clicked(lv_event_t * e)
{
    g_is_am = !g_is_am;
    const char *text = g_is_am ? "AM" : "PM";
    lv_label_set_text(ui_Label7, text);
    ESP_LOGI(MAIN_TAG, "AM/PM toggled to: %s", text);
}

// Event handler for Screen5 Save button
static void ui_event_Screen5_Save_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Save date/time button clicked");
    
    if (lvgl_port_lock(-1)) {
        // Get values from text areas
        const char *month_str = lv_textarea_get_text(ui_TextArea5);
        const char *day_str = lv_textarea_get_text(ui_TextArea6);
        const char *year_str = lv_textarea_get_text(ui_TextArea7);
        const char *hour_str = lv_textarea_get_text(ui_TextArea4);
        const char *minute_str = lv_textarea_get_text(ui_TextArea1);
        const char *second_str = lv_textarea_get_text(ui_TextArea3);
        
        // Convert to integers
        uint8_t month = atoi(month_str);
        uint8_t day = atoi(day_str);
        uint8_t year = atoi(year_str) % 100; // DS3231 uses 2-digit year
        uint8_t hour = atoi(hour_str);
        uint8_t minute = atoi(minute_str);
        uint8_t second = atoi(second_str);
        
        // Adjust hour for AM/PM
        if (!g_is_am && hour < 12) {
            hour += 12; // PM: add 12 (except 12 PM which stays 12)
        } else if (g_is_am && hour == 12) {
            hour = 0; // 12 AM is 0 in 24h format
        }
        
        ESP_LOGI(MAIN_TAG, "Setting time: %02d/%02d/%02d %02d:%02d:%02d", month, day, year, hour, minute, second);
        
        // Write to Chronodot
        esp_err_t err = chronodot_set_time(year, month, day, hour, minute, second);
        if (err != ESP_OK) {
            ESP_LOGE(MAIN_TAG, "Failed to set time on Chronodot");
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        } else {
            apply_chronodot_local_to_system(year, month, day, hour, minute, second);
// ai-generated-end
        }
        
        lvgl_port_unlock();
    }
    
    // Return to settings
    lv_scr_load(ui_Screen2);
}

// Modal dialog for token refresh failure
static void show_token_refresh_dialog(void)
{
    if (!lvgl_port_lock(-1)) {
        ESP_LOGE(MAIN_TAG, "Failed to lock LVGL for token refresh dialog");
        return;
    }
    
    // Close existing dialog if open
    if (g_token_refresh_dialog) {
        lv_obj_del(g_token_refresh_dialog);
        g_token_refresh_dialog = NULL;
    }
    
    // Create modal dialog
    g_token_refresh_dialog = lv_obj_create(lv_scr_act());
    lv_obj_set_width(g_token_refresh_dialog, 320);
    lv_obj_set_height(g_token_refresh_dialog, 180);
    lv_obj_center(g_token_refresh_dialog);
    lv_obj_set_style_bg_color(g_token_refresh_dialog, lv_color_hex(0x2C2C2C), 0);
    lv_obj_set_style_bg_opa(g_token_refresh_dialog, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_token_refresh_dialog, 2, 0);
    lv_obj_set_style_border_color(g_token_refresh_dialog, lv_color_hex(0x4CAF50), 0);
    lv_obj_set_style_radius(g_token_refresh_dialog, 10, 0);
    
    // Message label
    lv_obj_t *label = lv_label_create(g_token_refresh_dialog);
    lv_label_set_text(label, "OAuth token expired or revoked.\nPlease re-authorize in Settings.");
    lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 20);
    
    // Try Again button
    lv_obj_t *try_again_btn = lv_btn_create(g_token_refresh_dialog);
    lv_obj_set_width(try_again_btn, 120);
    lv_obj_set_height(try_again_btn, 40);
    lv_obj_set_style_bg_color(try_again_btn, lv_color_hex(0x4CAF50), 0);
    lv_obj_align(try_again_btn, LV_ALIGN_BOTTOM_LEFT, 20, -20);
    
    lv_obj_t *try_again_label = lv_label_create(try_again_btn);
    lv_label_set_text(try_again_label, "Try Again");
    lv_obj_center(try_again_label);
    lv_obj_set_style_text_color(try_again_label, lv_color_hex(0xFFFFFF), 0);
    
    lv_obj_add_event_cb(try_again_btn, token_refresh_dialog_try_again, LV_EVENT_CLICKED, NULL);
    
    // Forget button
    lv_obj_t *forget_btn = lv_btn_create(g_token_refresh_dialog);
    lv_obj_set_width(forget_btn, 120);
    lv_obj_set_height(forget_btn, 40);
    lv_obj_set_style_bg_color(forget_btn, lv_color_hex(0xF44336), 0);
    lv_obj_align(forget_btn, LV_ALIGN_BOTTOM_RIGHT, -20, -20);
    
    lv_obj_t *forget_label = lv_label_create(forget_btn);
    lv_label_set_text(forget_label, "Forget");
    lv_obj_center(forget_label);
    lv_obj_set_style_text_color(forget_label, lv_color_hex(0xFFFFFF), 0);
    
    lv_obj_add_event_cb(forget_btn, token_refresh_dialog_forget, LV_EVENT_CLICKED, NULL);
    
    lvgl_port_unlock();
}

// Try Again button handler - retry the operation
static void token_refresh_dialog_try_again(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Try Again clicked - closing dialog");
    
    if (!lvgl_port_lock(-1)) {
        ESP_LOGE(MAIN_TAG, "Failed to lock LVGL");
        return;
    }
    
    if (g_token_refresh_dialog) {
        lv_obj_del(g_token_refresh_dialog);
        g_token_refresh_dialog = NULL;
    }
    
    lvgl_port_unlock();
    
    // Retry calendar initialization
    ESP_LOGI(MAIN_TAG, "Retrying calendar initialization");
    xTaskCreate(gcal_init_task, "gcal_init", 8192, NULL, 5, &gcal_init_task_handle);
}

// Forget button handler - clear OAuth credentials
static void token_refresh_dialog_forget(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Forget clicked - clearing OAuth credentials");
    
    if (!lvgl_port_lock(-1)) {
        ESP_LOGE(MAIN_TAG, "Failed to lock LVGL");
        return;
    }
    
    if (g_token_refresh_dialog) {
        lv_obj_del(g_token_refresh_dialog);
        g_token_refresh_dialog = NULL;
    }
    
    lvgl_port_unlock();
    
    // Clear OAuth tokens
    gcal_oauth_logout();
    ESP_LOGI(MAIN_TAG, "OAuth credentials cleared");
}

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
static lv_obj_t *g_clock_setup_dialog = NULL;

static void clock_setup_dialog_set_clock(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Set Clock clicked");

    if (!lvgl_port_lock(-1)) {
        ESP_LOGE(MAIN_TAG, "Failed to lock LVGL");
        return;
    }

    if (g_clock_setup_dialog) {
        lv_obj_del(g_clock_setup_dialog);
        g_clock_setup_dialog = NULL;
    }

    lvgl_port_unlock();

    populate_screen5_from_chronodot();
    lv_scr_load(ui_Screen5);
}

static void clock_setup_dialog_later(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Clock setup dismissed");

    if (!lvgl_port_lock(-1)) {
        ESP_LOGE(MAIN_TAG, "Failed to lock LVGL");
        return;
    }

    if (g_clock_setup_dialog) {
        lv_obj_del(g_clock_setup_dialog);
        g_clock_setup_dialog = NULL;
    }

    lvgl_port_unlock();
}

static void show_clock_setup_dialog(void)
{
    if (!lvgl_port_lock(-1)) {
        ESP_LOGE(MAIN_TAG, "Failed to lock LVGL for clock setup dialog");
        return;
    }

    if (g_clock_setup_dialog) {
        lv_obj_del(g_clock_setup_dialog);
        g_clock_setup_dialog = NULL;
    }

    g_clock_setup_dialog = lv_obj_create(lv_scr_act());
    lv_obj_set_width(g_clock_setup_dialog, 320);
    lv_obj_set_height(g_clock_setup_dialog, 180);
    lv_obj_center(g_clock_setup_dialog);
    lv_obj_set_style_bg_color(g_clock_setup_dialog, lv_color_hex(0x2C2C2C), 0);
    lv_obj_set_style_bg_opa(g_clock_setup_dialog, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_clock_setup_dialog, 2, 0);
    lv_obj_set_style_border_color(g_clock_setup_dialog, lv_color_hex(0x4CAF50), 0);
    lv_obj_set_style_radius(g_clock_setup_dialog, 10, 0);

    lv_obj_t *label = lv_label_create(g_clock_setup_dialog);
    lv_label_set_text(label, "The clock is not set.\nSet the date and time.");
    lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t *set_btn = lv_btn_create(g_clock_setup_dialog);
    lv_obj_set_width(set_btn, 120);
    lv_obj_set_height(set_btn, 40);
    lv_obj_set_style_bg_color(set_btn, lv_color_hex(0x4CAF50), 0);
    lv_obj_align(set_btn, LV_ALIGN_BOTTOM_LEFT, 20, -20);

    lv_obj_t *set_label = lv_label_create(set_btn);
    lv_label_set_text(set_label, "Set Clock");
    lv_obj_center(set_label);
    lv_obj_set_style_text_color(set_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_event_cb(set_btn, clock_setup_dialog_set_clock, LV_EVENT_CLICKED, NULL);

    lv_obj_t *later_btn = lv_btn_create(g_clock_setup_dialog);
    lv_obj_set_width(later_btn, 120);
    lv_obj_set_height(later_btn, 40);
    lv_obj_set_style_bg_color(later_btn, lv_color_hex(0x757575), 0);
    lv_obj_align(later_btn, LV_ALIGN_BOTTOM_RIGHT, -20, -20);

    lv_obj_t *later_label = lv_label_create(later_btn);
    lv_label_set_text(later_label, "Later");
    lv_obj_center(later_label);
    lv_obj_set_style_text_color(later_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_event_cb(later_btn, clock_setup_dialog_later, LV_EVENT_CLICKED, NULL);

    lvgl_port_unlock();
}

static esp_err_t apply_chronodot_local_to_system(uint8_t year, uint8_t month, uint8_t day,
                                                 uint8_t hour, uint8_t minute, uint8_t second)
{
    time_t utc = timezone_local_to_utc(2000 + year, month, day, hour, minute, second);
    if (utc < 0) {
        ESP_LOGE(MAIN_TAG, "Failed to convert Chronodot local time to UTC");
        return ESP_FAIL;
    }

    struct tm utc_tm;
    if (gmtime_r(&utc, &utc_tm) == NULL) {
        ESP_LOGE(MAIN_TAG, "Failed to split UTC time");
        return ESP_FAIL;
    }

    return chronodot_apply_system_time((uint8_t)((utc_tm.tm_year + 1900) % 100),
                                       (uint8_t)(utc_tm.tm_mon + 1),
                                       (uint8_t)utc_tm.tm_mday,
                                       (uint8_t)utc_tm.tm_hour,
                                       (uint8_t)utc_tm.tm_min,
                                       (uint8_t)utc_tm.tm_sec);
}

static void timezone_screen_refresh(void)
{
    if (g_timezone_dropdown) {
        lv_dropdown_set_selected(g_timezone_dropdown, (uint16_t)timezone_selected_index());
    }
    if (g_timezone_dst_checkbox) {
        if (timezone_dst_enabled()) {
            lv_obj_add_state(g_timezone_dst_checkbox, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(g_timezone_dst_checkbox, LV_STATE_CHECKED);
        }
    }
}

static void ui_event_Screen2_Timezone_clicked(lv_event_t * e)
{
    ESP_LOGI(MAIN_TAG, "Timezone button clicked");
    timezone_screen_refresh();
    lv_scr_load(g_timezone_screen);
}

static void ui_event_Timezone_Save_clicked(lv_event_t * e)
{
    int index = (int)lv_dropdown_get_selected(g_timezone_dropdown);
    bool dst_enabled = lv_obj_has_state(g_timezone_dst_checkbox, LV_STATE_CHECKED);
    if (timezone_save(index, dst_enabled) != ESP_OK) {
        ESP_LOGE(MAIN_TAG, "Failed to save timezone settings");
        return;
    }

    if (chronodot_clock_is_set()) {
        uint8_t year, month, day, hour, minute, second;
        if (chronodot_get_time(&year, &month, &day, &hour, &minute, &second) == ESP_OK) {
            apply_chronodot_local_to_system(year, month, day, hour, minute, second);
        }
    }

    lv_scr_load(ui_Screen2);
}

static void ui_event_Timezone_Back_clicked(lv_event_t * e)
{
    lv_scr_load(ui_Screen2);
}

static void timezone_screen_create(void)
{
    lv_obj_t *btn = lv_btn_create(ui_Container6);
    lv_obj_set_width(btn, LV_SIZE_CONTENT);
    lv_obj_set_height(btn, LV_SIZE_CONTENT);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_left(btn, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(btn, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(btn, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(btn, 10, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *btn_label = lv_label_create(btn);
    lv_obj_set_align(btn_label, LV_ALIGN_CENTER);
    lv_label_set_text(btn_label, "Set timezone");
    lv_obj_add_event_cb(btn, ui_event_Screen2_Timezone_clicked, LV_EVENT_CLICKED, NULL);

    g_timezone_screen = lv_obj_create(NULL);
    lv_obj_clear_flag(g_timezone_screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(g_timezone_screen);
    lv_obj_set_align(title, LV_ALIGN_TOP_MID);
    lv_obj_set_y(title, 5);
    lv_label_set_text(title, "Timezone");

    lv_obj_t *zone_label = lv_label_create(g_timezone_screen);
    lv_obj_align(zone_label, LV_ALIGN_TOP_MID, 0, 70);
    lv_label_set_text(zone_label, "Timezone");

    char options[512];
    options[0] = '\0';
    for (int i = 0; i < timezone_count(); i++) {
        if (i > 0) {
            strncat(options, "\n", sizeof(options) - strlen(options) - 1);
        }
        strncat(options, timezone_label(i), sizeof(options) - strlen(options) - 1);
    }

    g_timezone_dropdown = lv_dropdown_create(g_timezone_screen);
    lv_obj_set_width(g_timezone_dropdown, 420);
    lv_obj_align(g_timezone_dropdown, LV_ALIGN_TOP_MID, 0, 100);
    lv_dropdown_set_options(g_timezone_dropdown, options);

    g_timezone_dst_checkbox = lv_checkbox_create(g_timezone_screen);
    lv_checkbox_set_text(g_timezone_dst_checkbox, "Automatically adjust for daylight saving time");
    lv_obj_align(g_timezone_dst_checkbox, LV_ALIGN_TOP_MID, 0, 170);

    lv_obj_t *save_btn = lv_btn_create(g_timezone_screen);
    lv_obj_set_width(save_btn, 140);
    lv_obj_set_height(save_btn, 50);
    lv_obj_align(save_btn, LV_ALIGN_BOTTOM_LEFT, 40, -30);
    lv_obj_t *save_label = lv_label_create(save_btn);
    lv_label_set_text(save_label, "Save");
    lv_obj_center(save_label);
    lv_obj_add_event_cb(save_btn, ui_event_Timezone_Save_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *back_btn = lv_btn_create(g_timezone_screen);
    lv_obj_set_width(back_btn, 140);
    lv_obj_set_height(back_btn, 50);
    lv_obj_align(back_btn, LV_ALIGN_BOTTOM_RIGHT, -40, -30);
    lv_obj_t *back_label = lv_label_create(back_btn);
    lv_label_set_text(back_label, "Back");
    lv_obj_center(back_label);
    lv_obj_add_event_cb(back_btn, ui_event_Timezone_Back_clicked, LV_EVENT_CLICKED, NULL);

    timezone_screen_refresh();
}
// ai-generated-end

void app_main()
{
    // Initialize WiFi manager
    ESP_ERROR_CHECK(wifi_manager_init());

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    ESP_ERROR_CHECK(timezone_init());

    // I2C is started by the LCD init. Chronodot reads must happen after that.
    waveshare_esp32_s3_rgb_lcd_init();
    wavesahre_rgb_lcd_bl_on();

    ESP_ERROR_CHECK(chronodot_init());
    if (chronodot_clock_is_set()) {
        uint8_t year, month, day, hour, minute, second;
        if (chronodot_get_time(&year, &month, &day, &hour, &minute, &second) == ESP_OK) {
            apply_chronodot_local_to_system(year, month, day, hour, minute, second);
        }
    } else {
        ESP_LOGW(MAIN_TAG, "Chronodot clock is not set; system time was not loaded");
    }
// ai-generated-end
    
    // Initialize Google Calendar API
    ESP_ERROR_CHECK(gcal_oauth_init());
    ESP_ERROR_CHECK(gcal_api_init());
    
    // Register callback to start calendar initialization after token refresh
    // Must be done before WiFi auto-connect since WiFi may connect and trigger refresh immediately
    gcal_oauth_set_refresh_callback(token_refresh_success_callback);
    
    ESP_LOGI(MAIN_TAG, "Display SquareLine UI");
    // Lock the mutex due to the LVGL APIs are not thread-safe
    if (lvgl_port_lock(-1)) {
        ui_init(); // Initialize SquareLine Studio UI

        // Wire Screen4 keyboard to its text area
        lv_keyboard_set_textarea(ui_Keyboard2, ui_TextArea2);
        
        // Initialize calendar with current date from Chronodot
        uint8_t year, month, day, hour, minute, second;
        esp_err_t err = chronodot_get_time(&year, &month, &day, &hour, &minute, &second);
        if (err == ESP_OK) {
            lv_calendar_set_today_date(ui_Calendar3, 2000 + year, month, day);
            lv_calendar_set_showed_date(ui_Calendar3, 2000 + year, month);
            
            // Track the calendar's showed date for event handler
            g_calendar_showed_date.year = 2000 + year;
            g_calendar_showed_date.month = month;
            g_calendar_showed_date.day = day;
        } else {
            // Chronodot not ready - calendar will be initialized when Chronodot provides data
            ESP_LOGW(MAIN_TAG, "Chronodot not ready, calendar date loading pending");
            // Do not initialize calendar - wait for Chronodot to provide valid time
        }
        
        // Note: Screen1 is loaded by ui_init() automatically
        
        // Register event handlers for Screen1
        lv_obj_add_event_cb(ui_SettingsButton, ui_event_Screen1_Settings_clicked, LV_EVENT_CLICKED, NULL);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        lv_obj_add_event_cb(ui_BackScreenButton, ui_event_Screen1_PrevDay_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_NextScreenButtonText, ui_event_Screen1_NextDay_clicked, LV_EVENT_CLICKED, NULL);
// ai-generated-end
        
        // Register calendar date selection event handler (Phase 1: logging only)
        lv_obj_add_event_cb(ui_Calendar3, ui_event_Calendar3_value_changed, LV_EVENT_VALUE_CHANGED, NULL);
        
        // Register CLICKED event handlers for calendar header arrow buttons
        lv_obj_t *header_child = lv_obj_get_child(ui_Calendar3_header, 0); // Left arrow
        if (header_child) {
            lv_obj_add_event_cb(header_child, ui_event_CalendarHeader_arrow_clicked, LV_EVENT_CLICKED, NULL);
        }
        header_child = lv_obj_get_child(ui_Calendar3_header, 2); // Right arrow
        if (header_child) {
            lv_obj_add_event_cb(header_child, ui_event_CalendarHeader_arrow_clicked, LV_EVENT_CLICKED, NULL);
        }
        
        // Register custom draw hooks on the calendar's button matrix to render event chip labels
        {
            lv_obj_t *calendar_btnm = lv_calendar_get_btnmatrix(ui_Calendar3);
            lv_obj_add_event_cb(calendar_btnm, calendar_chip_draw_part_begin_cb, LV_EVENT_DRAW_PART_BEGIN, NULL);
            lv_obj_add_event_cb(calendar_btnm, calendar_chip_draw_part_end_cb, LV_EVENT_DRAW_PART_END, NULL);
        }
        
        // Register event handlers for Screen2
        lv_obj_add_event_cb(ui_Button7, ui_event_Screen2_Back_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button5, ui_event_Screen2_WiFi_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button8, ui_event_Screen2_DateTime_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button6, ui_event_Screen2_OAuth_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button15, ui_event_Screen2_Calendars_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button17, ui_event_Screen2_WiFiPower_clicked, LV_EVENT_CLICKED, NULL);

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        timezone_screen_create();
// ai-generated-end
        
        // Gray out "Select Google Calendars" button if OAuth is not set up
        if (!gcal_oauth_is_authenticated()) {
            lv_obj_add_state(ui_Button15, LV_STATE_DISABLED);
        }
        
        // Register event handlers for Screen3
        lv_obj_add_event_cb(ui_Button4, ui_event_Screen3_Refresh_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button1, ui_event_Screen3_Next_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button10, ui_event_Screen3_Back_clicked, LV_EVENT_CLICKED, NULL);
        
        // Register event handlers for Screen4
        lv_obj_add_event_cb(ui_Button11, ui_event_Screen4_Back_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button9, ui_event_Screen4_Save_clicked, LV_EVENT_CLICKED, NULL);
        
        // Register event handlers for Screen5
        lv_obj_add_event_cb(ui_TextArea4, ui_event_Screen5_NumericField_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_TextArea1, ui_event_Screen5_NumericField_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_TextArea3, ui_event_Screen5_NumericField_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_TextArea5, ui_event_Screen5_NumericField_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_TextArea6, ui_event_Screen5_NumericField_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_TextArea7, ui_event_Screen5_NumericField_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button2, ui_event_Screen5_AMPM_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button3, ui_event_Screen5_Save_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button12, ui_event_Screen5_Back_clicked, LV_EVENT_CLICKED, NULL);
        
        // Register event handlers for Screen6
        lv_obj_add_event_cb(ui_Button16, ui_event_Screen6_Back_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button13, ui_event_Screen6_Mobile_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button14, ui_event_Screen6_DeviceCode_clicked, LV_EVENT_CLICKED, NULL);
        
        // Register event handlers for Screen7
        lv_obj_add_event_cb(ui_Button18, ui_event_Screen7_Back_clicked, LV_EVENT_CLICKED, NULL);
        
        // Register event handlers for Screen8
        lv_obj_add_event_cb(ui_Button19, ui_event_Screen8_NoPowerSave_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button20, ui_event_Screen8_PowerSave_clicked, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(ui_Button21, ui_event_Screen8_Back_clicked, LV_EVENT_CLICKED, NULL);
        
        // Release the mutex
        lvgl_port_unlock();
    }

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (!chronodot_clock_is_set()) {
        show_clock_setup_dialog();
    }
// ai-generated-end
    
    // Auto-connect to saved WiFi network (non-blocking, runs in background)
    wifi_auto_connect();
    
    // Initial update of Screen1 from Chronodot
    update_screen1_from_chronodot();
    
    // Start calendar initialization task if OAuth tokens exist
    // OAuth component will handle token refresh when WiFi connects
    if (gcal_oauth_is_authenticated()) {
        xTaskCreate(gcal_init_task, "gcal_init", 16384, NULL, 5, &gcal_init_task_handle);
    }
    
    // Create periodic timer for Chronodot updates (1 second)
    const esp_timer_create_args_t chronodot_timer_args = {
        .callback = &chronodot_update_timer_callback,
        .name = "chronodot_update_timer"
    };
    ESP_ERROR_CHECK(esp_timer_create(&chronodot_timer_args, &chronodot_update_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(chronodot_update_timer, 5000000)); // 5 seconds - only updates UI when minute changes (I2C shared with GT911)
    
    // WiFi scanning only happens during setup, not periodically
    // Periodic WiFi scan timer disabled to save resources
    // Initial scan only happens if not already connected
    if (wifi_has_ip()) {
        ESP_LOGI(MAIN_TAG, "WiFi already connected with IP, skipping initial scan");
    } else {
        ESP_LOGI(MAIN_TAG, "WiFi not connected, starting initial WiFi scan");
        wifi_scan_networks(wifi_scan_complete_callback);
    }
}
