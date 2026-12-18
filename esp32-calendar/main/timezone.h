// ai-generated-file: no rewrites. service: Cursor. family: Grok 4.7
#ifndef TIMEZONE_H
#define TIMEZONE_H

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TIMEZONE_DEFAULT_ID "MST"

esp_err_t timezone_init(void);

int timezone_count(void);
const char *timezone_id(int index);
const char *timezone_label(int index);
int timezone_selected_index(void);
bool timezone_dst_enabled(void);
bool timezone_selected_observes_dst(void);

esp_err_t timezone_save(int index, bool dst_enabled);

// Convert Chronodot local wall time to a UTC epoch using the saved zone and DST setting.
time_t timezone_local_to_utc(int year, int month, int day, int hour, int minute, int second);

#ifdef __cplusplus
}
#endif

#endif // TIMEZONE_H
