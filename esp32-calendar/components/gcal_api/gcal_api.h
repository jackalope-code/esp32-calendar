#ifndef GCAL_API_H
#define GCAL_API_H

#include <esp_err.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_CALENDARS 20
#define MAX_EVENTS 50
#define MAX_CALENDAR_ID_LEN 256
#define MAX_CALENDAR_NAME_LEN 128
#define MAX_EVENT_TITLE_LEN 128
#define MAX_EVENT_DESC_LEN 512  // Google API allows up to 16384, but 512 is sufficient for display
#define MAX_EVENT_LOCATION_LEN 256  // Google API allows up to 1024, but 256 is sufficient for display
#define MAX_COLOR_HEX_LEN 9     // e.g. "#7986cb" + null terminator
#define MAX_MONTH_EVENTS 150
#define MAX_MONTH_EVENT_TITLE_LEN 32

typedef struct {
    char id[MAX_CALENDAR_ID_LEN];
    char name[MAX_CALENDAR_NAME_LEN];
    char color_hex[MAX_COLOR_HEX_LEN]; // e.g. "#7986cb", from Google's calendarList backgroundColor
    bool selected;
} gcal_calendar_t;

typedef struct {
    char title[MAX_EVENT_TITLE_LEN];
    char description[MAX_EVENT_DESC_LEN];
    char location[MAX_EVENT_LOCATION_LEN];
    int start_hour;
    int start_minute;
    int end_hour;
    int end_minute;
    bool is_all_day;
} gcal_event_t;

// Lightweight event representation for month-view chip labels.
// Only carries what's needed to draw a colored chip on a day cell.
typedef struct {
    uint8_t day;             // day of month [1..31]
    uint8_t calendar_index;  // index into the selected-calendars array passed to gcal_api_fetch_month_events
    char title[MAX_MONTH_EVENT_TITLE_LEN];
    bool is_all_day;
} gcal_month_event_t;

/**
 * @brief Initialize the Google Calendar API component
 * @return ESP_OK on success
 */
esp_err_t gcal_api_init(void);

/**
 * @brief Fetch the list of user's calendars
 * @param calendars Array to store calendar data
 * @param max_calendars Maximum number of calendars to fetch
 * @param out_count Number of calendars fetched
 * @return ESP_OK on success
 */
esp_err_t gcal_api_fetch_calendars(gcal_calendar_t *calendars, int max_calendars, int *out_count);

/**
 * @brief Fetch events for a specific date
 * @param date_str Date in RFC3339 format (e.g., "2024-01-15")
 * @param events Array to store event data
 * @param max_events Maximum number of events to fetch
 * @param out_count Number of events fetched
 * @return ESP_OK on success
 */
esp_err_t gcal_api_fetch_events(const char *date_str, gcal_event_t *events, int max_events, int *out_count);

/**
 * @brief Fetch lightweight events (title + day only) for an entire month, across all selected calendars.
 *        Intended for drawing colored "chip" labels on the calendar month view.
 * @param year Year (e.g. 2026)
 * @param month Month [1..12]
 * @param events Array to store month event data
 * @param max_events Maximum number of events to fetch (see MAX_MONTH_EVENTS)
 * @param out_count Number of events fetched
 * @return ESP_OK on success
 */
esp_err_t gcal_api_fetch_month_events(int year, int month, gcal_month_event_t *events, int max_events, int *out_count);

/**
 * @brief Set which calendars to fetch events from
 * @param calendars Array of calendars
 * @param count Number of calendars
 * @return ESP_OK on success
 */
esp_err_t gcal_api_set_selected_calendars(const gcal_calendar_t *calendars, int count);

#ifdef __cplusplus
}
#endif

#endif // GCAL_API_H
