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
3. Navigate to the project directory and build:
   ```cmd
   cd c:\Users\seand\Documents\Code\esp32-s3-touch-lcd-5\first_squareline_ui_program
   idf.py build
   ```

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
