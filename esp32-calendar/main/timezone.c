// ai-generated-file: no rewrites. service: Cursor. family: Grok 4.7
#include "timezone.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdlib.h>
#include <string.h>

static const char *TAG = "timezone";

#define TZ_NVS_NAMESPACE "tz_cfg"
#define TZ_NVS_KEY_ID "tz_id"
#define TZ_NVS_KEY_DST "dst_on"

typedef struct {
    const char *id;
    const char *label;
    int std_offset_hours;
    bool observes_dst;
} timezone_zone_t;

static const timezone_zone_t s_zones[] = {
    { "HST", "Hawaii (HST, UTC-10)", -10, false },
    { "AKST", "Alaska (AKST, UTC-9)", -9, true },
    { "PST", "Pacific (PST, UTC-8)", -8, true },
    { "MST", "Mountain (MST, UTC-7)", -7, true },
    { "AZ", "Arizona (MST, UTC-7, no DST)", -7, false },
    { "CST", "Central (CST, UTC-6)", -6, true },
    { "EST", "Eastern (EST, UTC-5)", -5, true },
    { "AST", "Atlantic (AST, UTC-4)", -4, true },
    { "UTC", "UTC", 0, false },
};

static int s_selected = 3; // MST
static bool s_dst_enabled = true;

static int day_of_week(int year, int month, int day)
{
    static const int offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = year;
    if (month < 3) {
        y -= 1;
    }
    return (y + y / 4 - y / 100 + y / 400 + offsets[month - 1] + day) % 7;
}

static int sunday_of_month(int year, int month, int nth)
{
    int dow = day_of_week(year, month, 1);
    int first_sunday = (dow == 0) ? 1 : (8 - dow);
    return first_sunday + (nth - 1) * 7;
}

static bool us_dst_active(int year, int month, int day, int hour)
{
    int start_day = sunday_of_month(year, 3, 2);
    int end_day = sunday_of_month(year, 11, 1);

    if (month < 3 || month > 11) {
        return false;
    }
    if (month > 3 && month < 11) {
        return true;
    }
    if (month == 3) {
        if (day > start_day) {
            return true;
        }
        if (day < start_day) {
            return false;
        }
        return hour >= 2;
    }

    if (day < end_day) {
        return true;
    }
    if (day > end_day) {
        return false;
    }
    return hour < 2;
}

static int find_zone(const char *id)
{
    for (int i = 0; i < timezone_count(); i++) {
        if (strcmp(s_zones[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

int timezone_count(void)
{
    return (int)(sizeof(s_zones) / sizeof(s_zones[0]));
}

const char *timezone_id(int index)
{
    if (index < 0 || index >= timezone_count()) {
        return TIMEZONE_DEFAULT_ID;
    }
    return s_zones[index].id;
}

const char *timezone_label(int index)
{
    if (index < 0 || index >= timezone_count()) {
        return s_zones[3].label;
    }
    return s_zones[index].label;
}

int timezone_selected_index(void)
{
    return s_selected;
}

bool timezone_dst_enabled(void)
{
    return s_dst_enabled;
}

bool timezone_selected_observes_dst(void)
{
    return s_zones[s_selected].observes_dst;
}

esp_err_t timezone_save(int index, bool dst_enabled)
{
    if (index < 0 || index >= timezone_count()) {
        return ESP_ERR_INVALID_ARG;
    }

    s_selected = index;
    s_dst_enabled = dst_enabled;

    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(TZ_NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open timezone NVS: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_str(nvs_handle, TZ_NVS_KEY_ID, s_zones[s_selected].id);
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs_handle, TZ_NVS_KEY_DST, s_dst_enabled ? 1 : 0);
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs_handle);
    }
    nvs_close(nvs_handle);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save timezone: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Timezone saved: %s, DST adjust %s",
             s_zones[s_selected].id, s_dst_enabled ? "on" : "off");
    return ESP_OK;
}

esp_err_t timezone_init(void)
{
    setenv("TZ", "UTC0", 1);
    tzset();

    s_selected = find_zone(TIMEZONE_DEFAULT_ID);
    if (s_selected < 0) {
        s_selected = 0;
    }
    s_dst_enabled = true;

    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(TZ_NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No saved timezone; defaulting to %s with DST adjust on", TIMEZONE_DEFAULT_ID);
        return ESP_OK;
    }

    char id[8] = {0};
    size_t id_len = sizeof(id);
    if (nvs_get_str(nvs_handle, TZ_NVS_KEY_ID, id, &id_len) == ESP_OK) {
        int index = find_zone(id);
        if (index >= 0) {
            s_selected = index;
        }
    }

    uint8_t dst_on = 1;
    if (nvs_get_u8(nvs_handle, TZ_NVS_KEY_DST, &dst_on) == ESP_OK) {
        s_dst_enabled = (dst_on != 0);
    }
    nvs_close(nvs_handle);

    ESP_LOGI(TAG, "Timezone loaded: %s, DST adjust %s",
             s_zones[s_selected].id, s_dst_enabled ? "on" : "off");
    return ESP_OK;
}

time_t timezone_local_to_utc(int year, int month, int day, int hour, int minute, int second)
{
    int offset_hours = s_zones[s_selected].std_offset_hours;
    if (s_dst_enabled && s_zones[s_selected].observes_dst &&
        us_dst_active(year, month, day, hour)) {
        offset_hours += 1;
    }

    struct tm local_as_utc = {0};
    local_as_utc.tm_year = year - 1900;
    local_as_utc.tm_mon = month - 1;
    local_as_utc.tm_mday = day;
    local_as_utc.tm_hour = hour;
    local_as_utc.tm_min = minute;
    local_as_utc.tm_sec = second;
    local_as_utc.tm_isdst = 0;

    time_t local_epoch = mktime(&local_as_utc);
    if (local_epoch < 0) {
        return (time_t)-1;
    }

    // MST is UTC-7, so UTC is local time minus a negative offset.
    return local_epoch - ((time_t)offset_hours * 3600);
}
