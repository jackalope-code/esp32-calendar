#ifndef GCAL_OAUTH_H
#define GCAL_OAUTH_H

#include <esp_err.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the OAuth2 component
 * @return ESP_OK on success
 */
esp_err_t gcal_oauth_init(void);

/**
 * @brief Start device code flow authentication
 * @param out_device_code Buffer to store device code (must be at least 256 bytes)
 * @param out_verification_url Buffer to store verification URL (must be at least 256 bytes)
 * @param out_user_code Buffer to store user code (must be at least 16 bytes)
 * @return ESP_OK on success
 */
esp_err_t gcal_oauth_start_device_flow(char *out_device_code, char *out_verification_url, char *out_user_code);

/**
 * @brief Poll for token completion in device code flow
 * @param device_code The device code from start_device_flow
 * @param out_access_token Buffer to store access token (must be at least 256 bytes)
 * @return ESP_OK if token obtained, ESP_ERR_TIMEOUT if still waiting, ESP_FAIL on error
 */
esp_err_t gcal_oauth_poll_token(const char *device_code, char *out_access_token);

/**
 * @brief Authenticate using manual credential entry
 * @param client_id OAuth client ID
 * @param client_secret OAuth client secret
 * @param out_access_token Buffer to store access token (must be at least 256 bytes)
 * @return ESP_OK on success
 */
esp_err_t gcal_oauth_manual_auth(const char *client_id, const char *client_secret, char *out_access_token);

// ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7
/**
 * @brief Check if stored credentials can authorize Calendar API calls.
 *        True when a refresh token is stored, or the access token is still valid.
 * @return true if a refresh token or an unexpired access token is stored
 */
// ai-generated-end
bool gcal_oauth_is_authenticated(void);

/**
 * @brief Get the current access token
 * @param out_token Buffer to store token (must be at least 256 bytes)
 * @return ESP_OK on success
 */
esp_err_t gcal_oauth_get_access_token(char *out_token);

/**
 * @brief Refresh the access token using refresh token
 * @return ESP_OK on success
 */
esp_err_t gcal_oauth_refresh_token(void);

/**
 * @brief Set callback to be called after successful token refresh
 * @param callback Function to call when token refresh succeeds
 */
void gcal_oauth_set_refresh_callback(void (*callback)(void));

/**
 * @brief Clear stored tokens (logout)
 * @return ESP_OK on success
 */
esp_err_t gcal_oauth_logout(void);

#ifdef __cplusplus
}
#endif

#endif // GCAL_OAUTH_H
