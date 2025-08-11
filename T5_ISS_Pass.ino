/******************************************************
 * Hamt5.ino — LilyGO T5 2.13" (T5D) — Next 3 ISS passes
 * Driver: GxEPD2_213_T5D
 * Strategy: visualpasses (days=10, minVis=60) +
 *           radiopasses (days=5, minEl=10/5),
 *           merge, de-duplicate, sort, display top 3
 * TZ: US Eastern (DST aware) | Refresh: every 10 minutes
 ******************************************************/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <time.h>
#include <ArduinoJson.h>

#include <GxEPD2_BW.h>
#include <Fonts/FreeSans9pt7b.h>

// ===================== USER CONFIG =====================
#define WIFI_SSID "WIFI_NAME_HERE"
#define WIFI_PASS "WIFI_PASS_HERE"

// QTH
static const double OBS_LAT   = 39.9516;
static const double OBS_LON   = -75.1580;
static const int    OBS_ALT_M = 10;    // meters

static const char* N2YO_API_KEY = "API_KEY_HERE";

// Timezone (US Eastern with DST)
static const char* TZ_EASTERN = "EST5EDT,M3.2.0/2,M11.1.0/2";

// Refresh cadence (minutes)
#define UPDATE_MINUTES 10

// Debug
#define DEBUG_SERIAL 1
#if DEBUG_SERIAL
  #define DBG(...) Serial.printf(__VA_ARGS__)
#else
  #define DBG(...)
#endif
// =======================================================


// ================== E-PAPER / DRIVER ===================
#define EPD_BUSY  4
#define EPD_RST   16
#define EPD_DC    17
#define EPD_CS    5
#define EPD_SCLK  18
#define EPD_MOSI  23
#define EPD_POWER_PRIMARY   2
#define EPD_POWER_FALLBACK 21

#define GxEPD2_DRIVER_CLASS GxEPD2_213_T5D
GxEPD2_BW<GxEPD2_DRIVER_CLASS, GxEPD2_DRIVER_CLASS::HEIGHT> display(
  GxEPD2_DRIVER_CLASS(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY)
);
// =======================================================


// ======================= MODEL =========================
struct ISSPass {
  time_t startUTC;
  time_t endUTC;
  int    durationSec;
  int    maxEl;
};

struct TmpPass { time_t s; time_t e; int dur; int el; };

ISSPass passes[3];         // final 3 to display
int passCount = 0;

String lastErr = "";
String lastURL = "";
// =======================================================


// ================== UTIL / SYSTEM ======================
void setPanelPower(int pin, bool on) {
  pinMode(pin, OUTPUT);
  digitalWrite(pin, on ? HIGH : LOW);
}

void powerPanel() {
  setPanelPower(EPD_POWER_PRIMARY, true);
  delay(50);
  setPanelPower(EPD_POWER_FALLBACK, true); // harmless if NC
  delay(50);
}

void ensureWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(250);
#if DEBUG_SERIAL
    Serial.print(".");
#endif
  }
#if DEBUG_SERIAL
  Serial.println();
  Serial.println(WiFi.status() == WL_CONNECTED ? "WiFi CONNECTED" : "WiFi FAILED");
  if (WiFi.status() == WL_CONNECTED) Serial.println(WiFi.localIP());
#endif
}

void ensureTime() {
#if DEBUG_SERIAL
  Serial.println("NTP sync…");
#endif
  configTzTime(TZ_EASTERN, "pool.ntp.org", "time.nist.gov");
  for (int i = 0; i < 20; i++) {
    if (time(nullptr) > 8 * 3600 * 24) break;
    delay(500);
  }
}

String fmtLocal12Compact(time_t utc) {
  static const char* DOW[7] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
  struct tm t; localtime_r(&utc, &t);
  int mon  = t.tm_mon + 1;
  int day  = t.tm_mday;
  int hr24 = t.tm_hour;
  int hr12 = hr24 % 12; if (hr12 == 0) hr12 = 12;
  int min  = t.tm_min;
  const char* ampm = (hr24 >= 12) ? "pm" : "am";
  char buf[48];
  snprintf(buf, sizeof(buf), "%s %d/%d %d:%02d%s", DOW[t.tm_wday], mon, day, hr12, min, ampm);
  return String(buf);
}

String fmtMinutes1(int sec) {
  float m = sec / 60.0f;
  char b[16];
  snprintf(b, sizeof(b), "%.1fmin", m);
  return String(b);
}
// =======================================================


// ===================== FETCHER =========================
bool parsePassArray(const String& body, bool isRadio, TmpPass* out, int& outCount, int outMax, String& err) {
  DynamicJsonDocument doc(64 * 1024);
  DeserializationError e = deserializeJson(doc, body);
  if (e) { err = e.c_str(); return false; }
  if (doc.containsKey("error")) { err = doc["error"].as<String>(); return false; }

  JsonArray arr = doc["passes"].as<JsonArray>();
  if (arr.isNull() || arr.size() == 0) { err = "No passes[]"; return false; }

  int i = 0;
  for (JsonObject p : arr) {
    if (i >= outMax) break;
    TmpPass tp{};
    tp.s = (time_t)p["startUTC"].as<long>();
    if (isRadio) {
      tp.e   = (time_t)p["endUTC"].as<long>();
      tp.dur = (int)(tp.e - tp.s);
    } else {
      tp.dur = p["duration"].isNull() ? 0 : p["duration"].as<int>();
      tp.e   = tp.s + tp.dur;
    }
    tp.el = p["maxEl"].isNull() ? 0 : p["maxEl"].as<int>();
    out[i++] = tp;
  }
  outCount = i;
  err = "";
  return true;
}

bool httpGET(const String& url, String& body, String& err) {
  lastURL = url;
#if DEBUG_SERIAL
  Serial.print("GET "); Serial.println(url);
#endif
  WiFiClientSecure cli; cli.setInsecure();
  HTTPClient https;
  if (!https.begin(cli, url)) { err = "HTTPS begin failed"; return false; }
  int code = https.GET();
  body = https.getString();
  https.end();
#if DEBUG_SERIAL
  Serial.printf("HTTP %d\n", code);
#endif
  if (code != HTTP_CODE_OK) { err = "HTTP " + String(code); return false; }
  err = "";
  return true;
}

bool isDup(const TmpPass& a, const TmpPass& b) {
  // duplicates if start times within 120 sec
  time_t dt = a.s > b.s ? (a.s - b.s) : (b.s - a.s);
  return dt <= 120;
}

void addUnique(TmpPass* buf, int& n, const TmpPass& cand, int maxN) {
  if (n >= maxN) return;
  for (int i = 0; i < n; i++) if (isDup(buf[i], cand)) return;
  buf[n++] = cand;
}

void sortByStart(TmpPass* buf, int n) {
  for (int i = 0; i < n - 1; i++) {
    for (int j = 0; j < n - 1 - i; j++) {
      if (buf[j].s > buf[j + 1].s) { TmpPass t = buf[j]; buf[j] = buf[j + 1]; buf[j + 1] = t; }
    }
  }
}

bool fetchAndMerge() {
  lastErr = "";
  const int MAX_COLLECT = 12;
  TmpPass collected[MAX_COLLECT];
  int nCollected = 0;

  String body, err;

  // 1) visualpasses days=10, minVis=60, alt=OBS_ALT_M
  {
    String url = String("https://api.n2yo.com/rest/v1/satellite/visualpasses/25544/") +
                 String(OBS_LAT, 6) + "/" + String(OBS_LON, 6) + "/" + String(OBS_ALT_M) + "/10/60/&apiKey=" + N2YO_API_KEY;
    if (httpGET(url, body, err)) {
      TmpPass temp[10]; int tn = 0;
      if (parsePassArray(body, false, temp, tn, 10, err)) {
        for (int i = 0; i < tn; i++) addUnique(collected, nCollected, temp[i], MAX_COLLECT);
      } else { lastErr = err; }
    } else { lastErr = err; }
  }

  // 2) visualpasses alt=0 (sometimes required)
  if (nCollected < 3) {
    String url = String("https://api.n2yo.com/rest/v1/satellite/visualpasses/25544/") +
                 String(OBS_LAT, 6) + "/" + String(OBS_LON, 6) + "/0/10/60/&apiKey=" + N2YO_API_KEY;
    if (httpGET(url, body, err)) {
      TmpPass temp[10]; int tn = 0;
      if (parsePassArray(body, false, temp, tn, 10, err)) {
        for (int i = 0; i < tn; i++) addUnique(collected, nCollected, temp[i], MAX_COLLECT);
      } else { lastErr = err; }
    } else { lastErr = err; }
  }

  // 3) radiopasses days=5, minEl=10, alt=OBS_ALT_M
  if (nCollected < 3) {
    String url = String("https://api.n2yo.com/rest/v1/satellite/radiopasses/25544/") +
                 String(OBS_LAT, 6) + "/" + String(OBS_LON, 6) + "/" + String(OBS_ALT_M) + "/5/10/&apiKey=" + N2YO_API_KEY;
    if (httpGET(url, body, err)) {
      TmpPass temp[10]; int tn = 0;
      if (parsePassArray(body, true, temp, tn, 10, err)) {
        for (int i = 0; i < tn; i++) addUnique(collected, nCollected, temp[i], MAX_COLLECT);
      } else { lastErr = err; }
    } else { lastErr = err; }
  }

  // 4) radiopasses alt=0, minEl=5 (more permissive)
  if (nCollected < 3) {
    String url = String("https://api.n2yo.com/rest/v1/satellite/radiopasses/25544/") +
                 String(OBS_LAT, 6) + "/" + String(OBS_LON, 6) + "/0/5/5/&apiKey=" + N2YO_API_KEY;
    if (httpGET(url, body, err)) {
      TmpPass temp[10]; int tn = 0;
      if (parsePassArray(body, true, temp, tn, 10, err)) {
        for (int i = 0; i < tn; i++) addUnique(collected, nCollected, temp[i], MAX_COLLECT);
      } else { lastErr = err; }
    } else { lastErr = err; }
  }

  if (nCollected == 0) return false;

  sortByStart(collected, nCollected);

  // Copy first 3 into global passes
  passCount = (nCollected >= 3 ? 3 : nCollected);
  for (int i = 0; i < passCount; i++) {
    passes[i].startUTC    = collected[i].s;
    passes[i].endUTC      = collected[i].e;
    passes[i].durationSec = collected[i].dur;
    passes[i].maxEl       = collected[i].el;
  }

#if DEBUG_SERIAL
  Serial.printf("Collected %d, displaying %d\n", nCollected, passCount);
  for (int i = 0; i < passCount; i++) {
    Serial.printf("#%d %ld dur=%ds el=%d\n", i + 1, (long)passes[i].startUTC, passes[i].durationSec, passes[i].maxEl);
  }
#endif

  return true;
}
// =======================================================


// ==================== RENDERING ========================
void drawCenteredText(const String& text, int y) {
  display.setFont(&FreeSans9pt7b);
  int16_t x1, y1; uint16_t w, h; display.getTextBounds(text, 0, y, &x1, &y1, &w, &h);
  int16_t x = (display.width() - w) / 2;
  display.setCursor(x, y); display.print(text);
}

String fmtLine(const ISSPass& p) {
  return fmtLocal12Compact(p.startUTC) + " | " + fmtMinutes1(p.durationSec);
}

void render(bool ok) {
  display.setRotation(1);        // landscape on T5D
  display.setFullWindow();
  display.setTextWrap(false);
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.setTextColor(GxEPD_BLACK);

    // Title
    drawCenteredText("ISS Passes", 18);

    int y = 44;
    display.setFont(&FreeSans9pt7b);

    if (!ok || passCount == 0) {
      display.setCursor(10, y);
      display.print("Error: "); display.print(lastErr);
      y += 18;
      display.setCursor(10, y);
      String u = lastURL.length() > 46 ? lastURL.substring(0, 46) + "…" : lastURL;
      display.print(u);
    } else {
      for (int i = 0; i < passCount; i++) {
        display.setCursor(10, y);
        display.print(fmtLine(passes[i]));
        y += 22;
      }
    }
  } while (display.nextPage());
}

void splash(const char* msg) {
  display.setRotation(1);
  display.setFullWindow();
  display.setTextWrap(false);
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.setTextColor(GxEPD_BLACK);
    drawCenteredText("ISS Passes", 18);
    display.setCursor(10, 44);
    display.setFont(&FreeSans9pt7b);
    display.print(msg);
  } while (display.nextPage());
}
// =======================================================


// ==================== SETUP / LOOP =====================
void setup() {
#if DEBUG_SERIAL
  Serial.begin(115200); delay(200);
#endif
  powerPanel();
  display.init(115200, true, 2, false);
  display.setTextColor(GxEPD_BLACK);

  splash("Init…");
  ensureWiFi();
  ensureTime();

  bool ok = fetchAndMerge();
  render(ok);
}

void loop() {
  delay((unsigned long)UPDATE_MINUTES * 60UL * 1000UL);
  if (WiFi.status() != WL_CONNECTED) ensureWiFi();

  bool ok = fetchAndMerge();
  render(ok);
}
