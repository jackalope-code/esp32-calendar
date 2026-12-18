| Supported Targets | ESP32-S3 |
| ----------------- | -------- |

| Supported LCD Controller    | ST7701 |
| ----------------------------| -------|

| Supported Touch Controller  |  GT911 |
| ----------------------------| -------|

# RGB Avoid Tearing Example

[esp_lcd](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/peripherals/lcd.html) provides several panel drivers out-of box, e.g. ST7789, SSD1306, NT35510. However, there're a lot of other panels on the market, it's beyond `esp_lcd` component's responsibility to include them all.

`esp_lcd` allows user to add their own panel drivers in the project scope (i.e. panel driver can live outside of esp-idf), so that the upper layer code like LVGL porting code can be reused without any modifications, as long as user-implemented panel driver follows the interface defined in the `esp_lcd` component.

This example demonstrates how to avoid tearing when using LVGL with RGB interface screens in an esp-idf project. The example will use the LVGL library to draw a stylish music player.

This example uses the [esp_timer](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/esp_timer.html) to generate the ticks needed by LVGL and uses a dedicated task to run the `lv_timer_handler()`. Since the LVGL APIs are not thread-safe, this example uses a mutex which be invoked before the call of `lv_timer_handler()` and released after it. The same mutex needs to be used in other tasks and threads around every LVGL (lv_...) related function call and code. For more porting guides, please refer to [LVGL porting doc](https://docs.lvgl.io/master/porting/index.html).

## Version Requirements

**IMPORTANT:** This project requires specific versions of ESP-IDF and LVGL:

- **ESP-IDF:** v5.5.4 (or compatible v5.5.x)
- **LVGL:** 8.x (specifically >8.3.9,<9 as specified in idf_component.yml)

The project code is written for ESP-IDF v5.5 with LVGL 8.x APIs. It is **not compatible** with ESP-IDF v6.0 or LVGL 9.x due to significant API changes in both frameworks.

### Setting up ESP-IDF v5.5 Environment

1. Install ESP-IDF v5.5.4 at `C:\esp\v5.5.4\esp-idf`
2. Activate the v5.5 environment in a new command prompt:
   ```cmd
   C:\esp\v5.5.4\esp-idf\export.bat
   ```
<!-- ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7 -->
3. Navigate to the `esp32-calendar` project directory and build:
   ```cmd
   cd esp32-calendar
   idf.py build
   ```
<!-- ai-generated-end -->

### Multi-Version ESP-IDF Setup

If you maintain multiple ESP-IDF versions on your system, ensure you activate the correct version before building. This project must be built with ESP-IDF v5.5.4 activated.

## How to use the example

## ESP-IDF Required

### Hardware Required

* An ESP32-S3R8 development board
* A ST7701 LCD panel, with RGB interface
* An USB cable for power supply and programming

### Hardware Connection

The connection between ESP Board and the LCD is as follows:

```
       ESP Board                           RGB  Panel
+-----------------------+              +-------------------+
|                   GND +--------------+GND                |
|                       |              |                   |
|                   3V3 +--------------+VCC                |
|                       |              |                   |
|                   PCLK+--------------+PCLK               |
|                       |              |                   |
|             DATA[15:0]+--------------+DATA[15:0]         |
|                       |              |                   |
|                  HSYNC+--------------+HSYNC              |
|                       |              |                   |
|                  VSYNC+--------------+VSYNC              |
|                       |              |                   |
|                     DE+--------------+DE                 |
|                       |              |                   |
|               BK_LIGHT+--------------+BLK                |
+-----------------------+              |                   |
                               3V3-----+DISP_EN            |
                                       |                   |
                                       +-------------------+
```

* The LCD parameters and GPIO number used by this example can be changed in [example_rgb_avoid_tearing.c](main/example_rgb_avoid_tearing.c). Especially, please pay attention to the **vendor specific initialization**, it can be different between manufacturers and should consult the LCD supplier for initialization sequence code.
* The LVGL parameters can be changed not only through `menuconfig` but also directly in `lvgl_conf.h`

### Configure the Project

Run `idf.py menuconfig` and navigate to `Example Configuration` menu.

### Build and Flash

Run `idf.py set-target esp32s3` to select the target chip.

Run `idf.py -p PORT build flash monitor` to build, flash and monitor the project. A fancy animation will show up on the LCD as expected.

The first time you run `idf.py` for the example will cost extra time as the build system needs to address the component dependencies and downloads the missing components from registry into `managed_components` folder.

(To exit the serial monitor, type ``Ctrl-]``.)

See the [Getting Started Guide](https://docs.espressif.com/projects/esp-idf/en/latest/get-started/index.html) for full steps to configure and use ESP-IDF to build projects.

## SquareLine Studio UI Export

This project uses SquareLine Studio for UI design. **Important:** SquareLine Studio overwrites UI files on export. Do not manually edit files in `components/ui/screens/` or `components/ui/ui.c` as your changes will be lost when exporting from SquareLine Studio.

**Recommended approach:**
- Configure navigation and event handlers directly in SquareLine Studio using the Events panel
- Set the initial screen in SquareLine Studio project settings
- Keep custom application logic in `main/main.c` and other non-UI files

**Files that are overwritten on export:**
- `components/ui/screens/ui_Screen*.c` - All screen implementation files
- `components/ui/screens/ui_Screen*.h` - All screen header files
- `components/ui/ui.c` - UI initialization file

**Files that are safe to edit:**
- `main/main.c` - Application logic and event handlers
- `components/ui/CMakeLists.txt` - Build configuration (add new screen files here after export)
- `sdkconfig.defaults` - Project configuration

## SquareLine Export Manual Changes Required

After exporting from SquareLine Studio, the following manual changes must be restored to maintain functionality:

### ui_Screen4.c
- **Line 76**: Add `lv_keyboard_set_textarea(ui_Keyboard2, ui_TextArea2);` after creating the textarea
- This line is required for the keyboard to update the text area when typing
- SquareLine does not automatically link the keyboard to the text area

### General Notes
- SquareLine exports overwrite all UI screen files in `components/ui/screens/`
- Always check for missing keyboard setup after export
- Custom event handlers in `main.c` are not affected by exports
- Font availability may vary - use fonts available in the LVGL build (e.g., `lv_font_montserrat_16` instead of `lv_font_montserrat_18`)

## Google Calendar OAuth2 Setup

This project uses Google Calendar API for calendar integration. OAuth2 credentials are required.

### Setting up credentials

1. Copy `secrets.h.example` to `secrets.h`:
   ```bash
   copy secrets.h.example secrets.h
   ```

2. Edit `secrets.h` and fill in your Google OAuth2 credentials:
   - `OAUTH_CLIENT_ID`: Your OAuth2 client ID from Google Cloud Console
   - `OAUTH_CLIENT_SECRET`: Your OAuth2 client secret from Google Cloud Console

3. The `secrets.h` file is `.gitignored` to keep your credentials private

### Google Cloud Console Setup

If you don't have OAuth2 credentials yet:

1. Go to https://console.cloud.google.com
2. Create a new project or select an existing one
3. Enable the Calendar API
4. Configure OAuth consent screen (External user type)
5. Create OAuth2 client ID (Desktop application type)
6. Copy the Client ID and Client Secret to `secrets.h`

<!-- ai-generated-start: no rewrites. service: Cursor. family: Grok 4.7 -->
### How OAuth works

The device uses Google's OAuth 2.0 device-code flow. The mobile-phone button on the OAuth screen is not implemented yet.

1. On the device, open Settings, then **Set up OAuth for Google Calendar**, then **Set up OAuth with device code**.
2. The device POSTs to `https://oauth2.googleapis.com/device/code` with the client ID, the `https://www.googleapis.com/auth/calendar.readonly` scope, and `access_type=offline`.
3. `prompt=consent` is added only when no refresh token is stored. That asks Google for a new refresh token on a fresh login. It is left off when a refresh token is already stored, and it is never sent on a token-refresh POST.
4. The screen shows `https://www.google.com/device` and a user code. Complete consent on a phone or computer.
5. The device polls `https://oauth2.googleapis.com/token` until Google returns an access token and a refresh token, or until the poll times out.
6. Both tokens, plus the access-token expiry, are stored in NVS namespace `gcal_oauth`, so they survive a power-off.

On later boots, if a refresh token is stored and the access token is missing, expired, or within five minutes of expiry, the device POSTs to `https://oauth2.googleapis.com/token` with `client_id`, `client_secret`, `refresh_token`, and `grant_type=refresh_token`. The same refresh runs before a Calendar API call when the access token needs renewal, and once more if Calendar returns HTTP 401.

Google's refresh response usually contains a new access token and omits `refresh_token`. The stored refresh token is kept in that case. It is replaced only when Google returns a new non-empty refresh token.

If the refresh POST returns HTTP 400 with `invalid_grant`, the stored tokens are cleared and the device asks for a new login. Other refresh failures leave the stored tokens in place so the next attempt can retry.

### OAuth limitations

- Calendar access is read-only (`calendar.readonly`).
- Login is device-code only. The mobile OAuth button does nothing yet.
- Access-token buffers are 256 bytes. A longer Google access token would be truncated.
- A refresh token can stop working if the user revokes access, or if it sits unused long enough for Google to expire it. The device then needs a new device-code login.
- Token refresh and Calendar calls need WiFi with an IP address.
- Access-token expiry is compared against the system clock. That clock is loaded from the Chronodot at startup when the RTC has been set. If the clock has not been set, expiry cannot be trusted across a reboot, and the device refreshes the access token instead of relying on the stored expiry.
- `secrets.h` must contain a client ID and secret for a Google Cloud OAuth client that is allowed to use the device-code flow.

## Clock and Chronodot

The Chronodot (DS3231) is the time source. It has a battery, so a clock that has already been set keeps running across power-off. This firmware does not use NTP or other time servers.

At startup, after the LCD init brings up I2C, the device reads the Chronodot. If the DS3231 oscillator-stop flag is clear and the stored date is valid, that local time is converted to UTC with the saved timezone and daylight-saving setting, then copied into the ESP system clock. Screen1, the calendar's "today" date, and OAuth expiry checks then use that time. OAuth initialization runs after this Chronodot read.

If the oscillator-stop flag is set, the I2C read fails, or the stored date is invalid, the clock is treated as unset. After the UI loads, a dialog asks to set the date and time. **Set Clock** opens the date/time screen. **Later** dismisses the dialog. The same screen is available from Settings with **Set date and time**. Saving writes the Chronodot, clears the oscillator-stop flag, and updates the system clock.

While the device is running, the Chronodot is read about every five seconds. When the minute changes, the system clock is set from the Chronodot again so it stays aligned with the RTC.

The Chronodot stores the local date and time entered on the device. Timezone conversion is implemented in firmware: `main/timezone.c` defaults to Mountain Time (MST) with daylight-saving adjustment on, stores `tz_id` and `dst_on` in NVS namespace `tz_cfg`, and converts Chronodot local time to UTC before the ESP system clock is set. When daylight-saving adjustment is on and the selected zone observes US daylight saving time, the conversion adds one hour during daylight saving time. Hawaii, Arizona, and UTC do not observe that rule. The firmware does not contact a time server.

There is no timezone selection support in the UI. `main/main.c` contains a draft Settings button and timezone screen, but that screen is not a finished timezone and daylight-saving UI. A proper timezone and daylight-saving time UI should be added at a future date.

Until the clock is set, Screen1 may not show a valid time, and OAuth cannot trust a stored access-token expiry.

## WiFi flow

WiFi starts in station mode during boot. Saved SSID and password are loaded from NVS namespace `wifi_creds`. If credentials exist, the device tries to connect, waiting for an IP address, with up to six attempts.

If there are no saved credentials, or auto-connect does not get an IP, the device scans and the user can connect from Settings:

1. Open Settings, then **Set up WiFi network connection**.
2. The device scans and lists networks with signal strength.
3. **Refresh networks** scans again. Select a network and tap **Next**.
4. Enter the password and save. The credentials are stored in NVS and the device connects.

**Change WiFi power usage** turns modem power save on or off and stores that choice in NVS.

OAuth login, token refresh, and Calendar downloads wait until WiFi has an IP address. After a successful token refresh, calendar loading starts if it is not already running.
<!-- ai-generated-end -->

## Troubleshooting

### Common Issues

**esp_timer Stack Overflow**
- **Symptom:** `***ERROR*** A stack overflow in task esp_timer has been detected`
- **Cause:** Making HTTP requests or other blocking operations from esp_timer callbacks
- **Solution:** Use FreeRTOS tasks instead of esp_timer for operations that require HTTP calls or significant stack. The esp_timer task has limited stack and is not suitable for network operations.
- **Example:** OAuth token polling was moved from esp_timer to a FreeRTOS task to avoid this issue.

**WiFi Association Refused**
- **Symptom:** `wifi:Association refused temporarily time XXXX, comeback time XXXX (TUs)`
- **Cause:** Router temporarily refusing new connections (router-side issue)
- **Solution:** Wait for the router to accept connections again, try a different WiFi network, or check router settings for MAC filtering or connection limits. This is not a code bug.

**OAuth Scope Invalid for Device Code Flow**
- **Symptom:** `HTTP status code: 400` with error `"invalid_scope"`
- **Cause:** Some OAuth scopes are not supported in device code flow
- **Solution:** Use broader scopes like `https://www.googleapis.com/auth/calendar` instead of more specific scopes like `https://www.googleapis.com/auth/calendar.events.readonly`

**HTTP Response Body Not Read**
- **Symptom:** HTTP 200 OK status but empty response body
- **Cause:** `esp_http_client_perform()` consumes response body internally without an event handler
- **Solution:** Configure an HTTP event handler callback to capture response data during `HTTP_EVENT_ON_DATA` events

**SquareLine Studio Export Overwrites UI Files**
- **Symptom:** Manual changes to UI files lost after SquareLine export
- **Cause:** SquareLine Studio overwrites UI files on export
- **Solution:** Keep custom logic in `main/main.c` and avoid editing files in `components/ui/screens/`. See "SquareLine Export Manual Changes Required" section above.

**Calendar Date Selection Not Working**
- **Symptom:** Tapping dates on calendar returns bogus date values (e.g., year=45216, month=-51)
- **Cause:** LVGL calendar date extraction APIs (`lv_calendar_get_pressed_date`, `lv_calendar_get_today_date`) return invalid data in this LVGL version
- **Status:** Known issue, not yet resolved. Calendar event fires correctly but date extraction is broken.
- **Workaround:** None currently. Date selection feature is disabled until a working solution is found.

**Calendar Event Description and Location Not Displaying**
- **Symptom:** Event descriptions and locations do not display on the device even when set in Google Calendar
- **Cause:** Google Calendar API response sometimes does not include these fields in the event data
- **Status:** Known issue, not yet resolved. Event title and times display correctly.
- **Workaround:** None currently. Description and location display is disabled until a working solution is found.

For any technical queries, please open an [issue](https://github.com/espressif/esp-iot-solution/issues) on GitHub. We will get back to you soon.
