#include "gcal_oauth.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_timer.h"
#include "time.h"
#include "sys/time.h"
#include "secrets.h"
#include "wifi_manager.h"
#include <string.h>

static const char *TAG = "gcal_oauth";

#define NVS_NAMESPACE "gcal_oauth"
#define NVS_KEY_ACCESS_TOKEN "access_token"
#define NVS_KEY_REFRESH_TOKEN "refresh_token"
#define NVS_KEY_TOKEN_EXPIRY "token_expiry"

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
// System time is loaded from the Chronodot at startup when that RTC is set.
// Until then gettimeofday is not a real Unix time, so expiry cannot be compared.
#define GCAL_OAUTH_TRUSTED_TIME_MIN 1704067200LL
// ai-generated-end

#define OAUTH_DEVICE_CODE_URL "https://oauth2.googleapis.com/device/code"
#define OAUTH_TOKEN_URL "https://oauth2.googleapis.com/token"

static char s_access_token[256] = {0};
static char s_refresh_token[256] = {0};
static int64_t s_token_expiry = 0;
static bool s_needs_token_refresh = false;
static bool s_token_refresh_in_progress = false;
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
static bool s_access_refreshed_this_boot = false;
// ai-generated-end
static void (*s_refresh_callback)(void) = NULL;

// Forward declaration
static void oauth_wifi_status_callback(bool connected, const char *ip_address);
static void token_refresh_task(void *pvParameters);

// Get current time in seconds (using RTC if available, fallback to esp_timer)
static int64_t get_current_time_seconds(void)
{
    struct timeval tv;
    if (gettimeofday(&tv, NULL) == 0) {
        return (int64_t)tv.tv_sec;
    }
    
    // Fallback to esp_timer (resets on boot, so not reliable across reboots)
    return esp_timer_get_time() / 1000000;
}

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
static bool access_token_needs_refresh(void)
{
    if (s_access_token[0] == '\0') {
        return true;
    }

    int64_t now = get_current_time_seconds();
    if (now < GCAL_OAUTH_TRUSTED_TIME_MIN && !s_access_refreshed_this_boot) {
        return true;
    }
    if (now >= s_token_expiry) {
        return true;
    }
    return (s_token_expiry - now) < 300;
}
// ai-generated-end

esp_err_t gcal_oauth_init(void)
{
    ESP_LOGI(TAG, "Initializing OAuth2 component");
    
    // Load tokens from NVS
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err == ESP_OK) {
        size_t len = sizeof(s_access_token);
        nvs_get_str(nvs_handle, NVS_KEY_ACCESS_TOKEN, s_access_token, &len);
        
        len = sizeof(s_refresh_token);
        esp_err_t rt_err = nvs_get_str(nvs_handle, NVS_KEY_REFRESH_TOKEN, s_refresh_token, &len);
        if (rt_err == ESP_OK && strlen(s_refresh_token) > 0) {
            ESP_LOGI(TAG, "Refresh token loaded from NVS (length: %d, first 4: %.4s, last 4: %.4s)", 
                     strlen(s_refresh_token), s_refresh_token, s_refresh_token + strlen(s_refresh_token) - 4);
        } else {
            ESP_LOGW(TAG, "No refresh token in NVS (err: %s)", esp_err_to_name(rt_err));
        }
        
        nvs_get_i64(nvs_handle, NVS_KEY_TOKEN_EXPIRY, &s_token_expiry);
        
        nvs_close(nvs_handle);
        
        if (strlen(s_access_token) > 0) {
            ESP_LOGI(TAG, "Loaded saved tokens from NVS");
        }

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        if (s_refresh_token[0] != '\0' && access_token_needs_refresh()) {
            ESP_LOGW(TAG, "Access token missing or expired; refreshing from stored refresh token");
// ai-generated-end
            if (wifi_has_ip()) {
                ESP_LOGI(TAG, "WiFi connected, attempting token refresh");
                esp_err_t refresh_err = gcal_oauth_refresh_token();
                if (refresh_err == ESP_OK) {
                    s_needs_token_refresh = false;
                } else if (refresh_err == ESP_ERR_NOT_SUPPORTED) {
                    ESP_LOGW(TAG, "Refresh token invalid; re-authorization required");
                    s_needs_token_refresh = false;
                } else {
                    ESP_LOGW(TAG, "Token refresh failed: %s (tokens preserved, will retry later)", esp_err_to_name(refresh_err));
                    s_needs_token_refresh = true;
                }
            } else {
                ESP_LOGW(TAG, "WiFi not connected, skipping token refresh (will retry when WiFi connects)");
                s_needs_token_refresh = true;
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
            }
        } else if (s_access_token[0] != '\0' && access_token_needs_refresh()) {
// ai-generated-end
            ESP_LOGW(TAG, "No refresh token available, clearing expired access token");
            gcal_oauth_logout();
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        } else if (s_access_token[0] != '\0') {
            int64_t now = get_current_time_seconds();
// ai-generated-end
            ESP_LOGI(TAG, "Token valid, expires in %lld seconds", s_token_expiry - now);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        }
// ai-generated-end
    } else {
        // No tokens found, clear any stale data
        ESP_LOGI(TAG, "No tokens found in NVS");
    }
    
    // Register WiFi status callback to retry token refresh when WiFi connects
    wifi_set_status_callback(oauth_wifi_status_callback);
    
    return ESP_OK;
}

// WiFi status callback to retry token refresh when WiFi connects
static void oauth_wifi_status_callback(bool connected, const char *ip_address)
{
    if (connected && ip_address && ip_address[0] != '\0' && s_needs_token_refresh && !s_token_refresh_in_progress) {
        ESP_LOGI(TAG, "WiFi connected, scheduling token refresh task");
        s_token_refresh_in_progress = true;
        xTaskCreate(token_refresh_task, "token_refresh", 8192, NULL, 5, NULL);
    }
}

// Task to perform token refresh (runs in separate task context to avoid sys_evt stack overflow)
static void token_refresh_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Token refresh task started");
    
    if (strlen(s_refresh_token) > 0) {
        esp_err_t refresh_err = gcal_oauth_refresh_token();
        if (refresh_err == ESP_OK) {
            s_needs_token_refresh = false;
            ESP_LOGI(TAG, "Token refresh successful");
            // Call registered callback if token refresh succeeded
            if (s_refresh_callback) {
                ESP_LOGI(TAG, "Calling token refresh callback");
                s_refresh_callback();
            } else {
                ESP_LOGW(TAG, "Token refresh callback is NULL");
            }
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
        } else if (refresh_err == ESP_ERR_NOT_SUPPORTED) {
            s_needs_token_refresh = false;
            ESP_LOGW(TAG, "Refresh token invalid; re-authorization required");
// ai-generated-end
        } else {
            ESP_LOGW(TAG, "Token refresh failed: %s", esp_err_to_name(refresh_err));
        }
    } else {
        ESP_LOGE(TAG, "No refresh token available");
    }
    
    s_token_refresh_in_progress = false;
    vTaskDelete(NULL);
}

// Event handler for HTTP client
typedef struct {
    char *buffer;
    size_t buffer_size;
    size_t bytes_read;
} response_buffer_t;

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    response_buffer_t *data = (response_buffer_t *)evt->user_data;
    switch (evt->event_id) {
        case HTTP_EVENT_ON_DATA:
            if (data && data->bytes_read < data->buffer_size) {
                int len = evt->data_len;
                if (len > data->buffer_size - data->bytes_read) {
                    len = data->buffer_size - data->bytes_read;
                }
                memcpy(data->buffer + data->bytes_read, evt->data, len);
                data->bytes_read += len;
            }
            break;
        default:
            break;
    }
    return ESP_OK;
}

esp_err_t gcal_oauth_start_device_flow(char *out_device_code, char *out_verification_url, char *out_user_code)
{
    const char *client_id = OAUTH_CLIENT_ID;
    
    ESP_LOGI(TAG, "Starting device code flow with client_id: %s", client_id);
    
    // Check WiFi connection
    extern bool wifi_is_connected(void);
    if (!wifi_is_connected()) {
        ESP_LOGE(TAG, "WiFi not connected. Cannot start OAuth flow.");
        return ESP_FAIL;
    }
    
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    // Interactive login only. prompt=consent is omitted when a refresh token is already stored.
// ai-generated-end
    char post_data[512];
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (s_refresh_token[0] == '\0') {
        snprintf(post_data, sizeof(post_data),
                 "client_id=%s&scope=https://www.googleapis.com/auth/calendar.readonly&access_type=offline&prompt=consent",
                 client_id);
    } else {
        snprintf(post_data, sizeof(post_data),
                 "client_id=%s&scope=https://www.googleapis.com/auth/calendar.readonly&access_type=offline",
                 client_id);
    }
// ai-generated-end
    
    ESP_LOGI(TAG, "Request body: %s", post_data);
    ESP_LOGI(TAG, "Request body length: %d", strlen(post_data));
    
    // Response buffer for event handler
    char buffer[1024] = {0};
    response_buffer_t response_data = { .buffer = buffer, .buffer_size = sizeof(buffer) - 1, .bytes_read = 0 };
    
    esp_http_client_config_t config = {
        .url = OAUTH_DEVICE_CODE_URL,
        .method = HTTP_METHOD_POST,
        .skip_cert_common_name_check = true,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 60000,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
        .user_data = &response_data,
        .event_handler = http_event_handler,
    };
    
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
    esp_http_client_set_header(client, "User-Agent", "ESP32-GCalendar/1.0");
    esp_http_client_set_post_field(client, post_data, strlen(post_data));
    
    esp_err_t err = esp_http_client_perform(client);
    
    int status = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "HTTP status code: %d", status);
    
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }
    
    // Response was captured by event handler
    buffer[response_data.bytes_read] = '\0';
    if (response_data.bytes_read > 0) {
        ESP_LOGI(TAG, "Response body: %s", buffer);
    } else {
        ESP_LOGW(TAG, "No response body captured (bytes_read=%d)", response_data.bytes_read);
    }
    
    esp_http_client_cleanup(client);
    
    // Log status for debugging
    if (status != 200) {
        ESP_LOGE(TAG, "HTTP request returned non-200 status: %d", status);
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "Device code response: %s", buffer);
    
    // Parse JSON response
    cJSON *json = cJSON_Parse(buffer);
    if (!json) {
        ESP_LOGE(TAG, "Failed to parse JSON response");
        return ESP_FAIL;
    }
    
    cJSON *device_code_json = cJSON_GetObjectItem(json, "device_code");
    cJSON *verification_url_json = cJSON_GetObjectItem(json, "verification_url");
    cJSON *user_code_json = cJSON_GetObjectItem(json, "user_code");
    
    if (!device_code_json || !verification_url_json || !user_code_json) {
        ESP_LOGE(TAG, "Missing required fields in response");
        cJSON_Delete(json);
        return ESP_FAIL;
    }
    
    strncpy(out_device_code, device_code_json->valuestring, 255);
    out_device_code[255] = '\0';
    strncpy(out_verification_url, verification_url_json->valuestring, 255);
    out_verification_url[255] = '\0';
    strncpy(out_user_code, user_code_json->valuestring, 15);
    out_user_code[15] = '\0';
    
    cJSON_Delete(json);
    
    ESP_LOGI(TAG, "Device code flow started. User code: %s", out_user_code);
    ESP_LOGI(TAG, "Visit: %s", out_verification_url);
    
    return ESP_OK;
}

esp_err_t gcal_oauth_poll_token(const char *device_code, char *out_access_token)
{
    const char *client_id = OAUTH_CLIENT_ID;
    const char *client_secret = OAUTH_CLIENT_SECRET;
    
    char post_data[512];
    snprintf(post_data, sizeof(post_data),
             "client_id=%s&client_secret=%s&grant_type=urn:ietf:params:oauth:grant-type:device_code&device_code=%s",
             client_id, client_secret, device_code);
    
    ESP_LOGI(TAG, "Token poll request body: %s", post_data);
    
    // Response buffer for event handler
    char buffer[1024] = {0};
    response_buffer_t response_data = { .buffer = buffer, .buffer_size = sizeof(buffer) - 1, .bytes_read = 0 };
    
    esp_http_client_config_t config = {
        .url = OAUTH_TOKEN_URL,
        .method = HTTP_METHOD_POST,
        .skip_cert_common_name_check = true,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
        .user_data = &response_data,
        .event_handler = http_event_handler,
    };
    
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
    esp_http_client_set_post_field(client, post_data, strlen(post_data));
    
    esp_err_t err = esp_http_client_perform(client);
    
    int status = esp_http_client_get_status_code(client);
    ESP_LOGD(TAG, "Token poll HTTP status: %d", status);
    
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Token poll HTTP request failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }
    
    // Response was captured by event handler
    buffer[response_data.bytes_read] = '\0';
    if (response_data.bytes_read > 0) {
        ESP_LOGD(TAG, "Token poll response: %s", buffer);
    }
    
    esp_http_client_cleanup(client);
    
    cJSON *json = cJSON_Parse(buffer);
    if (!json) {
        ESP_LOGE(TAG, "Failed to parse token poll JSON response");
        return ESP_FAIL;
    }
    
    cJSON *error = cJSON_GetObjectItem(json, "error");
    if (error) {
        const char *error_str = error->valuestring;
        cJSON *error_desc = cJSON_GetObjectItem(json, "error_description");
        const char *error_desc_str = error_desc ? error_desc->valuestring : "no description";
        
        ESP_LOGE(TAG, "OAuth error: %s - %s", error_str, error_desc_str);
        
        if (strcmp(error_str, "authorization_pending") == 0) {
            cJSON_Delete(json);
            return ESP_ERR_TIMEOUT; // Still waiting for user
        } else if (strcmp(error_str, "slow_down") == 0) {
            cJSON_Delete(json);
            return ESP_ERR_TIMEOUT; // Still waiting, poll slower
        } else {
            cJSON_Delete(json);
            return ESP_FAIL;
        }
    }
    
    cJSON *access_token_json = cJSON_GetObjectItem(json, "access_token");
    cJSON *refresh_token_json = cJSON_GetObjectItem(json, "refresh_token");
    cJSON *expires_in_json = cJSON_GetObjectItem(json, "expires_in");
    
    if (!access_token_json) {
        ESP_LOGE(TAG, "No access token in response");
        cJSON_Delete(json);
        return ESP_FAIL;
    }
    
    strncpy(out_access_token, access_token_json->valuestring, 255);
    out_access_token[255] = '\0';
    
    // Store tokens
    strncpy(s_access_token, out_access_token, sizeof(s_access_token) - 1);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    s_access_token[sizeof(s_access_token) - 1] = '\0';
    if (cJSON_IsString(refresh_token_json) && refresh_token_json->valuestring != NULL
        && refresh_token_json->valuestring[0] != '\0') {
// ai-generated-end
        ESP_LOGI(TAG, "Refresh token received from Google (length: %d)", strlen(refresh_token_json->valuestring));
        strncpy(s_refresh_token, refresh_token_json->valuestring, sizeof(s_refresh_token) - 1);
        s_refresh_token[sizeof(s_refresh_token) - 1] = '\0';
        ESP_LOGI(TAG, "Refresh token saved (length: %d, first 4: %.4s, last 4: %.4s)", 
                 strlen(s_refresh_token), s_refresh_token, s_refresh_token + strlen(s_refresh_token) - 4);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    } else if (s_refresh_token[0] == '\0') {
// ai-generated-end
        ESP_LOGW(TAG, "No refresh token in OAuth response - this may cause issues with long-term authentication");
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    } else {
        ESP_LOGI(TAG, "OAuth response omitted refresh token; keeping the stored refresh token");
    }
    s_access_refreshed_this_boot = true;
// ai-generated-end
    
    if (expires_in_json) {
        s_token_expiry = get_current_time_seconds() + expires_in_json->valueint;
    }
    
    // Save to NVS
    nvs_handle_t nvs_handle;
    nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    nvs_set_str(nvs_handle, NVS_KEY_ACCESS_TOKEN, s_access_token);
    if (strlen(s_refresh_token) > 0) {
        nvs_set_str(nvs_handle, NVS_KEY_REFRESH_TOKEN, s_refresh_token);
    }
    nvs_set_i64(nvs_handle, NVS_KEY_TOKEN_EXPIRY, s_token_expiry);
    esp_err_t commit_err = nvs_commit(nvs_handle);
    if (commit_err != ESP_OK) {
        ESP_LOGE(TAG, "NVS commit failed: %s", esp_err_to_name(commit_err));
    } else {
        ESP_LOGI(TAG, "Tokens saved to NVS successfully");
    }
    nvs_close(nvs_handle);
    
    cJSON_Delete(json);
    
    ESP_LOGI(TAG, "Authentication successful");
    return ESP_OK;
}

esp_err_t gcal_oauth_manual_auth(const char *client_id, const char *client_secret, char *out_access_token)
{
    // For manual entry, we'll use the device code flow but with provided credentials
    // This is a simplified approach - full OAuth2 with client credentials is more complex
    ESP_LOGI(TAG, "Manual auth not fully implemented, using device code flow");
    return gcal_oauth_start_device_flow(out_access_token, out_access_token, out_access_token);
}

bool gcal_oauth_is_authenticated(void)
{
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (s_refresh_token[0] != '\0') {
        return true;
    }
    if (s_access_token[0] == '\0' || access_token_needs_refresh()) {
        return false;
    }
    return true;
// ai-generated-end
}

esp_err_t gcal_oauth_get_access_token(char *out_token)
{
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (s_refresh_token[0] != '\0' && access_token_needs_refresh()) {
        esp_err_t err = gcal_oauth_refresh_token();
        if (err != ESP_OK) {
            return err;
        }
    } else if (s_access_token[0] == '\0' || access_token_needs_refresh()) {
        return ESP_ERR_NOT_SUPPORTED;
    }
// ai-generated-end

    strncpy(out_token, s_access_token, 255);
    out_token[255] = '\0';
    return ESP_OK;
}

esp_err_t gcal_oauth_refresh_token(void)
{
    if (strlen(s_refresh_token) == 0) {
        ESP_LOGE(TAG, "No refresh token available");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Attempting token refresh (refresh_token present: %d chars)", strlen(s_refresh_token));
    
    const char *client_id = OAUTH_CLIENT_ID;
    const char *client_secret = OAUTH_CLIENT_SECRET;
    
    // Build POST body with client_secret (required by Google)
    char post_data[768];
    strlcpy(post_data, "client_id=", sizeof(post_data));
    strlcat(post_data, client_id, sizeof(post_data));
    strlcat(post_data, "&client_secret=", sizeof(post_data));
    strlcat(post_data, client_secret, sizeof(post_data));
    strlcat(post_data, "&grant_type=refresh_token&refresh_token=", sizeof(post_data));
    strlcat(post_data, s_refresh_token, sizeof(post_data));
    
    ESP_LOGI(TAG, "Token refresh POST (client_id=%s, refresh_token_len=%d)", client_id, strlen(s_refresh_token));
    
    // Use event handler to capture response body (same pattern as poll_token)
    char buffer[1024] = {0};
    response_buffer_t response_data = { .buffer = buffer, .buffer_size = sizeof(buffer) - 1, .bytes_read = 0 };
    
    esp_http_client_config_t config = {
        .url = OAUTH_TOKEN_URL,
        .method = HTTP_METHOD_POST,
        .skip_cert_common_name_check = true,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
        .user_data = &response_data,
        .event_handler = http_event_handler,
    };
    
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
    esp_http_client_set_post_field(client, post_data, strlen(post_data));
    
    esp_err_t err = esp_http_client_perform(client);
    
    int status = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "Token refresh HTTP status: %d", status);
    
    esp_http_client_cleanup(client);
    
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
        return err;
    }
    
    buffer[response_data.bytes_read] = '\0';
    ESP_LOGI(TAG, "Token refresh response body: %s", buffer);
    
    if (status != 200) {
        ESP_LOGE(TAG, "Token refresh failed with HTTP status %d", status);

        cJSON *json = cJSON_Parse(buffer);
        if (json) {
            cJSON *error = cJSON_GetObjectItem(json, "error");
            cJSON *error_desc = cJSON_GetObjectItem(json, "error_description");
            if (error && cJSON_IsString(error)) {
                ESP_LOGE(TAG, "OAuth refresh error: %s - %s", error->valuestring,
                         (error_desc && cJSON_IsString(error_desc)) ? error_desc->valuestring : "no description");
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
                if (status == 400 && strcmp(error->valuestring, "invalid_grant") == 0) {
// ai-generated-end
                    ESP_LOGW(TAG, "Refresh token expired or revoked; clearing stored tokens");
                    cJSON_Delete(json);
                    gcal_oauth_logout();
                    return ESP_ERR_NOT_SUPPORTED;
                }
            }
            cJSON_Delete(json);
        }

        return ESP_FAIL;
    }
    
    cJSON *json = cJSON_Parse(buffer);
    if (!json) {
        ESP_LOGE(TAG, "Failed to parse JSON response");
        return ESP_FAIL;
    }
    
    cJSON *access_token_json = cJSON_GetObjectItem(json, "access_token");
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    cJSON *refresh_token_json = cJSON_GetObjectItem(json, "refresh_token");
// ai-generated-end
    cJSON *expires_in_json = cJSON_GetObjectItem(json, "expires_in");
    
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (!cJSON_IsString(access_token_json) || access_token_json->valuestring == NULL
        || access_token_json->valuestring[0] == '\0') {
// ai-generated-end
        ESP_LOGE(TAG, "No access token in refresh response");
        cJSON_Delete(json);
        return ESP_FAIL;
    }
    
    strncpy(s_access_token, access_token_json->valuestring, sizeof(s_access_token) - 1);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    s_access_token[sizeof(s_access_token) - 1] = '\0';

    if (cJSON_IsString(refresh_token_json) && refresh_token_json->valuestring != NULL
        && refresh_token_json->valuestring[0] != '\0') {
        strncpy(s_refresh_token, refresh_token_json->valuestring, sizeof(s_refresh_token) - 1);
        s_refresh_token[sizeof(s_refresh_token) - 1] = '\0';
    }
    
    if (cJSON_IsNumber(expires_in_json)) {
// ai-generated-end
        s_token_expiry = get_current_time_seconds() + expires_in_json->valueint;
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    } else {
        s_token_expiry = get_current_time_seconds() + 3600;
    }
    s_access_refreshed_this_boot = true;
    
    // Save to NVS. Google omits refresh_token on refresh; keep the stored one.
// ai-generated-end
    nvs_handle_t nvs_handle;
    nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    nvs_set_str(nvs_handle, NVS_KEY_ACCESS_TOKEN, s_access_token);
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    if (s_refresh_token[0] != '\0') {
        nvs_set_str(nvs_handle, NVS_KEY_REFRESH_TOKEN, s_refresh_token);
    }
// ai-generated-end
    nvs_set_i64(nvs_handle, NVS_KEY_TOKEN_EXPIRY, s_token_expiry);
    esp_err_t commit_err = nvs_commit(nvs_handle);
    if (commit_err != ESP_OK) {
        ESP_LOGE(TAG, "NVS commit failed during refresh: %s", esp_err_to_name(commit_err));
    } else {
        ESP_LOGI(TAG, "Refreshed token saved to NVS successfully");
    }
    nvs_close(nvs_handle);
    
    cJSON_Delete(json);
    
    ESP_LOGI(TAG, "Token refreshed successfully");
    return ESP_OK;
}

void gcal_oauth_set_refresh_callback(void (*callback)(void))
{
    s_refresh_callback = callback;
}

esp_err_t gcal_oauth_logout(void)
{
    memset(s_access_token, 0, sizeof(s_access_token));
    memset(s_refresh_token, 0, sizeof(s_refresh_token));
    s_token_expiry = 0;
// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
    s_access_refreshed_this_boot = false;
    s_needs_token_refresh = false;
// ai-generated-end
    
    nvs_handle_t nvs_handle;
    nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    nvs_erase_key(nvs_handle, NVS_KEY_ACCESS_TOKEN);
    nvs_erase_key(nvs_handle, NVS_KEY_REFRESH_TOKEN);
    nvs_erase_key(nvs_handle, NVS_KEY_TOKEN_EXPIRY);
    nvs_commit(nvs_handle);
    nvs_close(nvs_handle);
    
    ESP_LOGI(TAG, "Logged out successfully");
    return ESP_OK;
}
