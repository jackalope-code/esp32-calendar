#include "gcal_api.h"
#include "gcal_oauth.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"
#include <string.h>

static const char *TAG = "gcal_api";

#define CALENDAR_LIST_URL "https://www.googleapis.com/calendar/v3/users/me/calendarList"
#define EVENTS_URL "https://www.googleapis.com/calendar/v3/calendars"

static gcal_calendar_t s_selected_calendars[MAX_CALENDARS];
static int s_selected_count = 0;

// HTTP event handler to capture response body
static char *s_response_buffer = NULL;
static int s_buffer_size = 0;

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    switch (evt->event_id) {
        case HTTP_EVENT_ON_DATA:
            if (!s_response_buffer) {
                s_buffer_size = 8192;
                s_response_buffer = malloc(s_buffer_size);
                if (!s_response_buffer) {
                    ESP_LOGE(TAG, "Failed to allocate response buffer");
                    return ESP_FAIL;
                }
                s_response_buffer[0] = '\0';
            }
            
            int current_len = strlen(s_response_buffer);
            int data_len = evt->data_len;
            
            if (current_len + data_len >= s_buffer_size) {
                s_buffer_size *= 2;
                char *new_buffer = realloc(s_response_buffer, s_buffer_size);
                if (!new_buffer) {
                    ESP_LOGE(TAG, "Failed to reallocate response buffer");
                    free(s_response_buffer);
                    s_response_buffer = NULL;
                    return ESP_FAIL;
                }
                s_response_buffer = new_buffer;
            }
            
            memcpy(s_response_buffer + current_len, evt->data, data_len);
            s_response_buffer[current_len + data_len] = '\0';
            break;
            
        case HTTP_EVENT_DISCONNECTED:
            if (s_response_buffer) {
                free(s_response_buffer);
                s_response_buffer = NULL;
                s_buffer_size = 0;
            }
            break;
            
        default:
            break;
    }
    
    return ESP_OK;
}

esp_err_t gcal_api_init(void)
{
    ESP_LOGI(TAG, "Initializing Google Calendar API");
    memset(s_selected_calendars, 0, sizeof(s_selected_calendars));
    s_selected_count = 0;
    return ESP_OK;
}

esp_err_t gcal_api_fetch_calendars(gcal_calendar_t *calendars, int max_calendars, int *out_count)
{
    char access_token[256];
    esp_err_t err = gcal_oauth_get_access_token(access_token);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get access token");
        return err;
    }

    char url[512];
    snprintf(url, sizeof(url), "%s?maxResults=%d", CALENDAR_LIST_URL, max_calendars);

    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .skip_cert_common_name_check = true,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = http_event_handler,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    
    char auth_header[512];
    snprintf(auth_header, sizeof(auth_header), "Bearer %s", access_token);
    esp_http_client_set_header(client, "Authorization", auth_header);

    err = esp_http_client_perform(client);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    int status = (err == ESP_OK) ? esp_http_client_get_status_code(client) : 0;
    if (err != ESP_OK || status == 401) {
        if (status != 401) {
// ai-generated-end
            ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        }
// ai-generated-end
        
        // Handle authentication error (401) - try token refresh
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        if (status == 401 || err == ESP_ERR_NOT_SUPPORTED) {
            ESP_LOGW(TAG, "HTTP 401 from Calendar API, refreshing access token");
// ai-generated-end
            esp_http_client_cleanup(client);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
            if (s_response_buffer) {
                free(s_response_buffer);
                s_response_buffer = NULL;
                s_buffer_size = 0;
            }
// ai-generated-end
            
            err = gcal_oauth_refresh_token();
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Token refresh failed");
                return err; // Return error to caller to show dialog
            }
            
            // Retry with new token
            err = gcal_oauth_get_access_token(access_token);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Failed to get refreshed access token");
                return err;
            }
            
            client = esp_http_client_init(&config);
            snprintf(auth_header, sizeof(auth_header), "Bearer %s", access_token);
            esp_http_client_set_header(client, "Authorization", auth_header);
            
            err = esp_http_client_perform(client);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "HTTP request failed after refresh: %s", esp_err_to_name(err));
                esp_http_client_cleanup(client);
                return err;
            }
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
            status = esp_http_client_get_status_code(client);
// ai-generated-end
        } else {
            esp_http_client_cleanup(client);
            return err;
        }
    }

    ESP_LOGI(TAG, "HTTP status: %d", status);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (status == 401) {
        if (s_response_buffer) {
            free(s_response_buffer);
            s_response_buffer = NULL;
            s_buffer_size = 0;
        }
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }
// ai-generated-end

    char *response = s_response_buffer;
    if (!response) {
        ESP_LOGE(TAG, "No response data captured");
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    ESP_LOGD(TAG, "Calendar list response: %s", response);

    cJSON *json = cJSON_Parse(response);
    free(response);
    s_response_buffer = NULL;
    s_buffer_size = 0;
    esp_http_client_cleanup(client);
    if (!json) {
        ESP_LOGE(TAG, "Failed to parse JSON response");
        return ESP_FAIL;
    }

    cJSON *items = cJSON_GetObjectItem(json, "items");
    if (!items || !cJSON_IsArray(items)) {
        ESP_LOGE(TAG, "No items in response");
        cJSON_Delete(json);
        return ESP_FAIL;
    }

    int count = 0;
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, items) {
        if (count >= max_calendars) break;

        cJSON *id = cJSON_GetObjectItem(item, "id");
        cJSON *summary = cJSON_GetObjectItem(item, "summary");
        cJSON *bg_color = cJSON_GetObjectItem(item, "backgroundColor");

        if (id && summary) {
            strncpy(calendars[count].id, id->valuestring, MAX_CALENDAR_ID_LEN - 1);
            calendars[count].id[MAX_CALENDAR_ID_LEN - 1] = '\0';
            strncpy(calendars[count].name, summary->valuestring, MAX_CALENDAR_NAME_LEN - 1);
            calendars[count].name[MAX_CALENDAR_NAME_LEN - 1] = '\0';
            if (bg_color && bg_color->valuestring) {
                strncpy(calendars[count].color_hex, bg_color->valuestring, MAX_COLOR_HEX_LEN - 1);
                calendars[count].color_hex[MAX_COLOR_HEX_LEN - 1] = '\0';
            } else {
                strncpy(calendars[count].color_hex, "#4285f4", MAX_COLOR_HEX_LEN - 1); // Google Calendar default blue
                calendars[count].color_hex[MAX_COLOR_HEX_LEN - 1] = '\0';
            }
            calendars[count].selected = false;
            count++;
        }
    }

    cJSON_Delete(json);

    *out_count = count;
    ESP_LOGI(TAG, "Fetched %d calendars", count);
    return ESP_OK;
}

esp_err_t gcal_api_fetch_events(const char *date_str, gcal_event_t *events, int max_events, int *out_count)
{
    if (s_selected_count == 0) {
        ESP_LOGW(TAG, "No calendars selected");
        *out_count = 0;
        return ESP_OK;
    }

    char access_token[256];
    esp_err_t err = gcal_oauth_get_access_token(access_token);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get access token");
        return err;
    }

    int total_events = 0;

    for (int i = 0; i < s_selected_count && total_events < max_events; i++) {
        if (!s_selected_calendars[i].selected) continue;

        // URL-encode the calendar ID to handle special characters like #
        char encoded_id[512];
        int encoded_pos = 0;
        for (int j = 0; s_selected_calendars[i].id[j] != '\0' && encoded_pos < sizeof(encoded_id) - 1; j++) {
            char c = s_selected_calendars[i].id[j];
            if (c == '#') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%23");
            } else if (c == ' ') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%20");
            } else if (c == '/') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%2F");
            } else if (c == '?') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%3F");
            } else if (c == '&') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%26");
            } else if (c == '=') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%3D");
            } else {
                encoded_id[encoded_pos++] = c;
            }
        }
        encoded_id[encoded_pos] = '\0';

        char url[1024];
        // Use RFC3339 format with UTC timezone (Z suffix)
        snprintf(url, sizeof(url), "%s/%s/events?timeMin=%sT00:00:00Z&timeMax=%sT23:59:59Z&maxResults=%d&fields=items(description,location,summary,start,end)",
                 EVENTS_URL, encoded_id, date_str, date_str, max_events - total_events);
        ESP_LOGI(TAG, "Events URL: %s", url);

        esp_http_client_config_t config = {
            .url = url,
            .method = HTTP_METHOD_GET,
            .skip_cert_common_name_check = true,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .event_handler = http_event_handler,
            .buffer_size = 4096,
            .buffer_size_tx = 2048,
        };

        esp_http_client_handle_t client = esp_http_client_init(&config);
        
        char auth_header[512];
        snprintf(auth_header, sizeof(auth_header), "Bearer %s", access_token);
        esp_http_client_set_header(client, "Authorization", auth_header);

        int retry_count = 0;
        const int max_retries = 2;
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        bool refreshed_for_auth = false;
// ai-generated-end
        
        do {
            err = esp_http_client_perform(client);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
            int status = (err == ESP_OK) ? esp_http_client_get_status_code(client) : 0;
            if (err != ESP_OK || status == 401) {
                if (status != 401) {
// ai-generated-end
                    ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
                }
// ai-generated-end
                
                // Handle authentication error (401) - try token refresh
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
                if ((status == 401 || err == ESP_ERR_NOT_SUPPORTED) && !refreshed_for_auth) {
                    ESP_LOGW(TAG, "HTTP 401 from Calendar API, refreshing access token");
                    if (s_response_buffer) {
                        free(s_response_buffer);
                        s_response_buffer = NULL;
                        s_buffer_size = 0;
                    }
// ai-generated-end
                    esp_http_client_cleanup(client);
                    
                    err = gcal_oauth_refresh_token();
                    if (err != ESP_OK) {
                        ESP_LOGE(TAG, "Token refresh failed");
                        return err; // Return error to caller to show dialog
                    }
                    
                    // Retry with new token
                    err = gcal_oauth_get_access_token(access_token);
                    if (err != ESP_OK) {
                        ESP_LOGE(TAG, "Failed to get refreshed access token");
                        return err;
                    }
                    
                    client = esp_http_client_init(&config);
                    snprintf(auth_header, sizeof(auth_header), "Bearer %s", access_token);
                    esp_http_client_set_header(client, "Authorization", auth_header);
                    
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
                    refreshed_for_auth = true;
                    err = ESP_FAIL;
                    continue;
                }

                if (status == 401) {
                    if (s_response_buffer) {
                        free(s_response_buffer);
                        s_response_buffer = NULL;
                        s_buffer_size = 0;
                    }
                    esp_http_client_cleanup(client);
                    return ESP_FAIL;
                }
// ai-generated-end
                
                // Retry on connection errors (timeout, etc.)
                if (err == ESP_ERR_TIMEOUT) {
                    retry_count++;
                    if (retry_count <= max_retries) {
                        ESP_LOGW(TAG, "Connection error, retrying (%d/%d)...", retry_count, max_retries);
                        esp_http_client_cleanup(client);
                        vTaskDelay(pdMS_TO_TICKS(1000)); // Wait 1 second before retry
                        client = esp_http_client_init(&config);
                        snprintf(auth_header, sizeof(auth_header), "Bearer %s", access_token);
                        esp_http_client_set_header(client, "Authorization", auth_header);
                        continue;
                    }
                }
                
                // Other errors or max retries exceeded - skip this calendar
                esp_http_client_cleanup(client);
                break;
            }
        } while (err != ESP_OK && retry_count <= max_retries);
        
        // If we still failed after retries, skip to next calendar
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Skipping calendar %d after %d retries", i, retry_count);
            continue;
        }

        int status = esp_http_client_get_status_code(client);
        ESP_LOGI(TAG, "HTTP status: %d", status);

        char *response = s_response_buffer;
        if (!response) {
            ESP_LOGE(TAG, "No response data captured");
            esp_http_client_cleanup(client);
            continue;
        }

        ESP_LOGI(TAG, "Events response: %s", response);

        cJSON *json = cJSON_Parse(response);
        if (!json) {
            ESP_LOGE(TAG, "Failed to parse JSON response");
            free(response);
            s_response_buffer = NULL;
            s_buffer_size = 0;
            esp_http_client_cleanup(client);
            continue;
        }

        cJSON *items = cJSON_GetObjectItem(json, "items");
        if (items && cJSON_IsArray(items)) {
            cJSON *item = NULL;
            cJSON_ArrayForEach(item, items) {
                if (total_events >= max_events) break;

                cJSON *summary = cJSON_GetObjectItem(item, "summary");
                cJSON *description = cJSON_GetObjectItem(item, "description");
                cJSON *location = cJSON_GetObjectItem(item, "location");
                cJSON *start = cJSON_GetObjectItem(item, "start");
                cJSON *end = cJSON_GetObjectItem(item, "end");

                ESP_LOGI(TAG, "Parsing event: summary=%s, has_description=%d, has_location=%d", 
                         summary ? summary->valuestring : "NULL", 
                         description != NULL, 
                         location != NULL);

                if (summary) {
                    strncpy(events[total_events].title, summary->valuestring, MAX_EVENT_TITLE_LEN - 1);
                    events[total_events].title[MAX_EVENT_TITLE_LEN - 1] = '\0';
                }

                if (description) {
                    strncpy(events[total_events].description, description->valuestring, MAX_EVENT_DESC_LEN - 1);
                    events[total_events].description[MAX_EVENT_DESC_LEN - 1] = '\0';
                    ESP_LOGI(TAG, "Description found: '%s'", description->valuestring);
                } else {
                    ESP_LOGW(TAG, "No description field in event");
                }

                if (location) {
                    strncpy(events[total_events].location, location->valuestring, MAX_EVENT_LOCATION_LEN - 1);
                    events[total_events].location[MAX_EVENT_LOCATION_LEN - 1] = '\0';
                }

                // Parse start time
                if (start) {
                    cJSON *date_time = cJSON_GetObjectItem(start, "dateTime");
                    cJSON *date_only = cJSON_GetObjectItem(start, "date");
                    if (date_time) {
                        // Parse RFC3339 format: 2024-01-15T10:00:00Z
                        sscanf(date_time->valuestring, "%*d-%*d-%*dT%d:%d", 
                               &events[total_events].start_hour, &events[total_events].start_minute);
                        events[total_events].is_all_day = false;
                    } else if (date_only) {
                        // Date-only event (no time)
                        events[total_events].start_hour = 0;
                        events[total_events].start_minute = 0;
                        events[total_events].is_all_day = true;
                    }
                }

                // Parse end time
                if (end) {
                    cJSON *date_time = cJSON_GetObjectItem(end, "dateTime");
                    cJSON *date_only = cJSON_GetObjectItem(end, "date");
                    if (date_time) {
                        sscanf(date_time->valuestring, "%*d-%*d-%*dT%d:%d", 
                               &events[total_events].end_hour, &events[total_events].end_minute);
                    } else if (date_only) {
                        // Date-only event (no time)
                        events[total_events].end_hour = 0;
                        events[total_events].end_minute = 0;
                    }
                }

                total_events++;
            }
        }

        cJSON_Delete(json);
        free(response);
        s_response_buffer = NULL;
        s_buffer_size = 0;
        esp_http_client_cleanup(client);
    }

    *out_count = total_events;
    ESP_LOGI(TAG, "Fetched %d events for %s", total_events, date_str);
    return ESP_OK;
}

static int days_in_month(int year, int month)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2) {
        bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    return days[month - 1];
}

esp_err_t gcal_api_fetch_month_events(int year, int month, gcal_month_event_t *events, int max_events, int *out_count)
{
    if (s_selected_count == 0) {
        ESP_LOGW(TAG, "No calendars selected");
        *out_count = 0;
        return ESP_OK;
    }

    char access_token[256];
    esp_err_t err = gcal_oauth_get_access_token(access_token);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get access token");
        return err;
    }

    int last_day = days_in_month(year, month);
    int total_events = 0;

    for (int i = 0; i < s_selected_count && total_events < max_events; i++) {
        if (!s_selected_calendars[i].selected) continue;

        // URL-encode the calendar ID to handle special characters like #
        char encoded_id[512];
        int encoded_pos = 0;
        for (int j = 0; s_selected_calendars[i].id[j] != '\0' && encoded_pos < sizeof(encoded_id) - 1; j++) {
            char c = s_selected_calendars[i].id[j];
            if (c == '#') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%23");
            } else if (c == ' ') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%20");
            } else if (c == '/') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%2F");
            } else if (c == '?') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%3F");
            } else if (c == '&') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%26");
            } else if (c == '=') {
                encoded_pos += snprintf(encoded_id + encoded_pos, sizeof(encoded_id) - encoded_pos, "%%3D");
            } else {
                encoded_id[encoded_pos++] = c;
            }
        }
        encoded_id[encoded_pos] = '\0';

        char url[1024];
        // Use RFC3339 format with UTC timezone (Z suffix), spanning the whole month
        snprintf(url, sizeof(url),
                 "%s/%s/events?timeMin=%04d-%02d-01T00:00:00Z&timeMax=%04d-%02d-%02dT23:59:59Z&maxResults=%d&singleEvents=true&fields=items(summary,start,end)",
                 EVENTS_URL, encoded_id, year, month, year, month, last_day, max_events - total_events);
        ESP_LOGI(TAG, "Month events URL: %s", url);

        esp_http_client_config_t config = {
            .url = url,
            .method = HTTP_METHOD_GET,
            .skip_cert_common_name_check = true,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .event_handler = http_event_handler,
            .buffer_size = 4096,
            .buffer_size_tx = 2048,
        };

        esp_http_client_handle_t client = esp_http_client_init(&config);

        char auth_header[512];
        snprintf(auth_header, sizeof(auth_header), "Bearer %s", access_token);
        esp_http_client_set_header(client, "Authorization", auth_header);

        err = esp_http_client_perform(client);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        int status = (err == ESP_OK) ? esp_http_client_get_status_code(client) : 0;
        if (err != ESP_OK || status == 401) {
            if (status != 401) {
// ai-generated-end
                ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
            }

            if (status == 401 || err == ESP_ERR_NOT_SUPPORTED) {
                ESP_LOGW(TAG, "HTTP 401 from Calendar API, refreshing access token");
// ai-generated-end
                esp_http_client_cleanup(client);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
                if (s_response_buffer) {
                    free(s_response_buffer);
                    s_response_buffer = NULL;
                    s_buffer_size = 0;
                }
// ai-generated-end

                err = gcal_oauth_refresh_token();
                if (err != ESP_OK) {
                    ESP_LOGE(TAG, "Token refresh failed");
                    return err;
                }

                err = gcal_oauth_get_access_token(access_token);
                if (err != ESP_OK) {
                    ESP_LOGE(TAG, "Failed to get refreshed access token");
                    return err;
                }

                client = esp_http_client_init(&config);
                snprintf(auth_header, sizeof(auth_header), "Bearer %s", access_token);
                esp_http_client_set_header(client, "Authorization", auth_header);

                err = esp_http_client_perform(client);
                if (err != ESP_OK) {
                    ESP_LOGE(TAG, "HTTP request failed after refresh: %s", esp_err_to_name(err));
                    esp_http_client_cleanup(client);
                    return err;
                }
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
                status = esp_http_client_get_status_code(client);
// ai-generated-end
            } else {
                esp_http_client_cleanup(client);
                continue;
            }
        }

        ESP_LOGI(TAG, "HTTP status: %d", status);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        if (status == 401) {
            if (s_response_buffer) {
                free(s_response_buffer);
                s_response_buffer = NULL;
                s_buffer_size = 0;
            }
            esp_http_client_cleanup(client);
            continue;
        }
// ai-generated-end

        char *response = s_response_buffer;
        if (!response) {
            ESP_LOGE(TAG, "No response data captured");
            esp_http_client_cleanup(client);
            continue;
        }

        cJSON *json = cJSON_Parse(response);
        if (!json) {
            ESP_LOGE(TAG, "Failed to parse JSON response");
            free(response);
            s_response_buffer = NULL;
            s_buffer_size = 0;
            esp_http_client_cleanup(client);
            continue;
        }

        cJSON *items = cJSON_GetObjectItem(json, "items");
        if (items && cJSON_IsArray(items)) {
            cJSON *item = NULL;
            cJSON_ArrayForEach(item, items) {
                if (total_events >= max_events) break;

                cJSON *summary = cJSON_GetObjectItem(item, "summary");
                cJSON *start = cJSON_GetObjectItem(item, "start");

                if (!start) continue;

                int day = 0;
                bool is_all_day = false;

                cJSON *date_time = cJSON_GetObjectItem(start, "dateTime");
                cJSON *date_only = cJSON_GetObjectItem(start, "date");
                if (date_time && date_time->valuestring) {
                    int y, mo, d;
                    sscanf(date_time->valuestring, "%d-%d-%dT", &y, &mo, &d);
                    day = d;
                    is_all_day = false;
                } else if (date_only && date_only->valuestring) {
                    int y, mo, d;
                    sscanf(date_only->valuestring, "%d-%d-%d", &y, &mo, &d);
                    day = d;
                    is_all_day = true;
                }

                if (day < 1 || day > 31) continue;

                events[total_events].day = (uint8_t)day;
                events[total_events].calendar_index = (uint8_t)i;
                events[total_events].is_all_day = is_all_day;
                if (summary && summary->valuestring) {
                    strncpy(events[total_events].title, summary->valuestring, MAX_MONTH_EVENT_TITLE_LEN - 1);
                    events[total_events].title[MAX_MONTH_EVENT_TITLE_LEN - 1] = '\0';
                } else {
                    events[total_events].title[0] = '\0';
                }

                total_events++;
            }
        }

        cJSON_Delete(json);
        free(response);
        s_response_buffer = NULL;
        s_buffer_size = 0;
        esp_http_client_cleanup(client);
    }

    *out_count = total_events;
    ESP_LOGI(TAG, "Fetched %d month events for %04d-%02d", total_events, year, month);
    return ESP_OK;
}

esp_err_t gcal_api_set_selected_calendars(const gcal_calendar_t *calendars, int count)
{
    if (count > MAX_CALENDARS) {
        ESP_LOGE(TAG, "Too many calendars");
        return ESP_ERR_INVALID_ARG;
    }

    memcpy(s_selected_calendars, calendars, sizeof(gcal_calendar_t) * count);
    s_selected_count = count;
    
    ESP_LOGI(TAG, "Set %d selected calendars", count);
    return ESP_OK;
}
