ISS Passes on LilyGO T5 2.13" (ESP32)
Show the next 3 ISS flyovers for your location on a LilyGO T5 2.13" e-paper display.

Hardware: LilyGO T5 2.13" e-paper (ESP32) — https://lilygo.cc/products/t5-2-13inch-e-paper

Data source: N2YO visualpasses / radiopasses

Output: local date/time + duration (e.g., Thu 8/14 5:53am | 7.2min)

Refresh: every 10 minutes (configurable)

Demo (text)
        ISS Passes
Thu 8/14 5:53am | 7.2min
Fri 8/15 6:01am | 3.2min
Fri 8/15 6:11am | 2.2min

Requirements
Arduino IDE (ESP32 core)

ESP32 boards installed in Arduino IDE
Boards Manager URL:
https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json

Libraries (Library Manager):
GxEPD2
ArduinoJson

N2YO API Key
Create a (free) N2YO account and get an API key:
https://www.n2yo.com/login/register/

Paste your key into the sketch (see Configuration).

Configuration (in Hamt5.ino)
Edit the USER CONFIG block near the top:

cpp
Copy
Edit
// WiFi
#define WIFI_SSID "YOUR_WIFI"
#define WIFI_PASS "YOUR_PASSWORD"

// Your location
static const double OBS_LAT   = 39.9516;   // longitude
static const double OBS_LON   = -75.1580;  // latitude
static const int    OBS_ALT_M = 10;        // altitude (meters)

// N2YO API key
static const char* N2YO_API_KEY = "API_KEY_HERE";

// Timezone (change if needed)
static const char* TZ_EASTERN = "EST5EDT,M3.2.0/2,M11.1.0/2";

// Refresh cadence (minutes)
#define UPDATE_MINUTES 10
Display Driver (LilyGO T5 2.13")
This project targets the GDEW0213T5D panel:

#define GxEPD2_DRIVER_CLASS GxEPD2_213_T5D // GDEW0213T5D 104x212, UC8151D (WFT0213CZ16)

If your screen reports a different model (often printed on the ribbon cable/FPC), pick the matching driver.

Reference: In GxEPD2_display_selection_new_style.h, lines 26–125 list many drivers. You can comment/uncomment the one that matches your panel.
Example mapping:
GDEW0213T5D → GxEPD2_213_T5D // GDEW0213T5D 104x212, UC8151D (WFT0213CZ16)

Pins / Wiring
The sketch uses the common T5 pinout (on-board defaults):

makefile
Copy
Edit
EPD_BUSY = 4
EPD_RST  = 16
EPD_DC   = 17
EPD_CS   = 5
EPD_SCLK = 18
EPD_MOSI = 23
EPD power enable = 2 and/or 21 (both driven HIGH; harmless if only one is wired)
No wiring changes are needed on a stock LilyGO T5 2.13" board.

Build & Upload
Board: ESP32 Dev Module (works with LilyGO T5).

Upload Speed: 921600 (optional, faster).

Open T5_ISS_Pass.ino, fill in WiFi, lat/lon/alt, and N2YO key.

Upload and open Serial Monitor @ 115200 for logs.

On boot the display renders “ISS Passes” and then the next three passes (merged from visible + radio passes, de-duplicated and sorted).

Troubleshooting
Blank/garbled display

Verify the driver define: GxEPD2_213_T5D.

Try changing rotation (display.setRotation(0/1/2/3)).

Some T5 boards gate panel power on GPIO 2 or GPIO 21; this sketch enables both.

“InvalidInput” / no passes

The code tries visualpasses first with permissive params, then radiopasses, merges and sorts.

If still empty: current windows/filters may yield few passes. Check Serial Monitor; consider increasing days (e.g., 10) or relaxing thresholds (min visibility / min elevation).

WiFi/time not set

Confirm SSID/PASS and look for a valid IP in Serial Monitor.

NTP time sync must complete for correct local timestamps.

Notes
Defaults to US Eastern; change TZ_EASTERN for your locale.

Output is intentionally minimal for quick at-a-glance viewing on 2.13" e-paper.

License
MIT

Credits
Display driver: GxEPD2

ISS pass data: N2YO

Hardware: LilyGO T5 2.13" e-paper (https://lilygo.cc/products/t5-2-13inch-e-paper)