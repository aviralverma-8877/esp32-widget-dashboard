#include "market.h"
#include "portal.h"
#include "stock_ca.h"
#include <Adafruit_ST7789.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <qrcode.h>

extern const uint8_t roots[] asm("_binary_roots_bin_start");
Adafruit_ST7789 lcd(25, 26, 27);
Preferences prefs;
WebServer web(80);
DynamicJsonDocument cfg(2048);
String token;
bool configuring = false;
int page = 0;
const char *names[] = {"Clock", "Weather", "Stock", "Network"};
const uint16_t accent[] = {0x4fdb, 0xfda6, 0x870e, 0xbbff};
constexpr uint16_t bg = 0x0884;
struct Reading {
  char value[24], detail[42];
  uint32_t stamp;
  uint16_t detailColor;
};
Reading data_[2] = {};
QueueHandle_t results[2];

void line(int y, String s, int size, uint16_t color = 0xffff) {
  lcd.setTextSize(size);
  lcd.setTextColor(color);
  lcd.setCursor(max(0, (320 - int(s.length()) * 6 * size) / 2), y);
  lcd.print(s);
}
bool enabled(int i) { return cfg[names[i]] | false; }
void advance(int dir) {
  for (int attempt = 0; attempt < 4; ++attempt) {
    page = (page + dir + 4) % 4;
    if (enabled(page))
      return;
  }
  page = 0; // Keep setup reachable if an old configuration has no screens.
}
void draw() {
  static int previousPage = -1;
  static bool wasConnected = false;
  const bool connected = WiFi.isConnected();
  const bool newPage = previousPage != page;
  auto color = accent[page];
  if (newPage) {
    previousPage = page;
    lcd.fillScreen(bg);
    lcd.fillRoundRect(18, 16, 8, 18, 4, color);
    lcd.setTextColor(color);
    lcd.setTextSize(2);
    lcd.setCursor(36, 18);
    lcd.print(names[page]);
    lcd.drawFastHLine(18, 48, 284, 0x31c8);
    for (int i = 0; i < 4; i++)
      if (enabled(i))
        lcd.fillCircle(136 + i * 16, 233, 3, i == page ? color : 0x4208);
  }
  if (newPage || connected != wasConnected) {
    lcd.fillCircle(293, 24, 5, connected ? 0x870e : 0xf986);
    wasConnected = connected;
  }

  // Four content rows and a footer. Render changed text off-screen so the
  // display receives the new glyphs and background in one pass.
  struct Row {
    String text;
    uint16_t ink;
    int size;
  };
  static Row rows[5];
  static GFXcanvas1 canvas(320, 72);
  static uint16_t pixels[320];
  int index = 0;
  auto updateLine = [&](int y, const String &text, int size, uint16_t ink = 0xffff) {
    Row &old = rows[index++];
    if (!newPage && old.text == text && old.ink == ink && old.size == size)
      return;
    int height = 8 * (newPage ? size : max(size, old.size));
    old = {text, ink, size};
    if (!canvas.getBuffer()) {
      lcd.fillRect(0, y, 320, height, bg);
      line(y, text, size, ink);
      return;
    }
    canvas.fillScreen(0);
    canvas.setTextWrap(false);
    canvas.setTextSize(size);
    canvas.setTextColor(1);
    canvas.setCursor(max(0, (320 - int(text.length()) * 6 * size) / 2), 0);
    canvas.print(text);
    lcd.startWrite();
    lcd.setAddrWindow(0, y, 320, height);
    for (int row = 0; row < height; ++row) {
      const uint8_t *bits = canvas.getBuffer() + row * 40;
      for (int x = 0; x < 320; ++x)
        pixels[x] = (bits[x / 8] & (0x80 >> (x % 8))) ? ink : bg;
      lcd.writePixels(pixels, 320);
    }
    lcd.endWrite();
  };
  time_t now = time(nullptr);
  if (page == 0) {
    if (now < 1700000000) {
      updateLine(77, "Waiting for NTP", 2);
      updateLine(170, "", 2, color);
    } else {
      tm t;
      localtime_r(&now, &t);
      char buf[40];
      strftime(buf, sizeof buf, "%H:%M", &t);
      updateLine(77, buf, 9);
      strftime(buf, sizeof buf, "%a  %d %b %Y", &t);
      updateLine(170, buf, 2, color);
    }
  } else if (page == 3) {
    String ssid = connected ? WiFi.SSID() : String("Reconnecting...");
    updateLine(75, ssid, ssid.length() > 26 ? 1 : 2);
    updateLine(113, connected ? WiFi.localIP().toString() : String(), 2, color);
    String signal;
    if (connected) {
      int dbm = WiFi.RSSI();
      signal = String(dbm) + " dBm  " +
               (dbm >= -60 ? "Strong" : dbm >= -75 ? "Fair" : "Weak");
    }
    updateLine(149, signal, 2);
  } else {
    auto &r = data_[page - 1];
    updateLine(68,
         page == 1 ? String(cfg["city"].as<const char *>())
                   : String(cfg["symbol"].as<const char *>()),
         2, color);
    String v = r.stamp ? r.value
                       : (now < 1700000000 ? "Waiting for NTP" : "Loading...");
    updateLine(103, v, min(6, 50 / max(1, int(v.length()))));
    updateLine(169, r.detail, strlen(r.detail) > 25 ? 1 : 2, r.detailColor);
    String age;
    if (r.stamp) {
      uint32_t seconds = (millis() - r.stamp) / 1000;
      age = seconds < 60 ? String(seconds) + "s" : String(seconds / 60) + " min";
      age = "Fetched " + age + " ago";
      if (page == 2)
        age += market::pollSeconds(now) == 15 ? "  |  Market hours" : "  |  After hours";
    }
    updateLine(191, age, 1);
  }
  updateLine(216,
       connected ? "Setup at http://" + WiFi.localIP().toString()
                          : String("Offline / reconnecting"),
       1, 0xadd7);
}

// Only the feed worker touches this cache. Never age a cached value from
// the time of a failed request or overwrite it with an error message.
void resolveReading(Reading &result, Reading &lastGood, bool valid, uint32_t now) {
  result.stamp = now ? now : UINT32_MAX; // Zero means no reading yet.
  if (valid) {
    lastGood = result;
  } else if (lastGood.stamp) {
    snprintf(result.detail, sizeof result.detail, "Stale: %s", result.value);
    result.detailColor = 0xfda6;
    strcpy(result.value, lastGood.value);
    result.stamp = lastGood.stamp;
  }
}

enum class FetchResult { Success, RetryConnection, Failed };

FetchResult fetch(int i, bool retry = false) {
  static Reading lastGood[2] = {};
  bool valid = false;
  Reading r = {};
  r.detailColor = i ? ST77XX_WHITE : accent[1];
  WiFiClientSecure tls;
  // Verify the intermediate directly against GTS R4, avoiding the
  // cross-signed root at the end of Finnhub's served chain.
  if (i && !retry)
    tls.setCACert(stockRoot);
  else
    tls.setCACertBundle(roots);
  HTTPClient h;
  String url;
  if (i == 0) {
    url = "https://api.open-meteo.com/v1/forecast?latitude=" +
          String(cfg["lat"].as<double>(), 5) +
          "&longitude=" + String(cfg["lon"].as<double>(), 5) +
          "&current=temperature_2m,relative_humidity_2m,wind_speed_10m";
    if (cfg["fahrenheit"].as<bool>())
      url += "&temperature_unit=fahrenheit";
  } else
    url = "https://finnhub.io/api/v1/quote?symbol=" +
          String(cfg["symbol"].as<const char *>());
  h.useHTTP10(true);
  h.setConnectTimeout(12000);
  h.setTimeout(8000);
  h.begin(tls, url);
  if (i)
    h.addHeader("X-Finnhub-Token", cfg["key"].as<const char *>());
  int code = h.GET();
  DynamicJsonDocument d(2048);
  if (code < 0) {
    char message[96] = {};
    int err = tls.lastError(message, sizeof message);
    Serial.printf("%s client %d, TLS %d %s\n", names[i + 1], code, err, message);
    if (i && !retry) {
      h.end();
      return FetchResult::RetryConnection;
    }
    strcpy(r.value, "Connect failed");
    if (err < -1)
      snprintf(r.detail, sizeof r.detail, "TLS error %d", err);
    else
      snprintf(r.detail, sizeof r.detail, "Check Wi-Fi / DNS (%d)", code);
  } else if (i && code == 401)
    strcpy(r.value, "Check API key");
  else if (i && code == 429)
    strcpy(r.value, "Rate limited");
  else if (code != 200)
    snprintf(r.value, sizeof r.value, "HTTP %d", code);
  else if (deserializeJson(d, h.getStream()))
    strcpy(r.value, "Bad response");
  else if (!i && d["current"]["temperature_2m"].is<float>() &&
           d["current"]["relative_humidity_2m"].is<int>() &&
           d["current"]["wind_speed_10m"].is<float>()) {
    valid = true;
    auto c = d["current"];
    snprintf(r.value, sizeof r.value, "%.1f %s",
             c["temperature_2m"].as<float>(),
             cfg["fahrenheit"].as<bool>() ? "F" : "C");
    snprintf(r.detail, sizeof r.detail, "%d%% RH   %.0f km/h",
             c["relative_humidity_2m"].as<int>(),
             c["wind_speed_10m"].as<float>());
  } else if (i && d["c"].is<double>() && d["c"].as<double>() > 0) {
    valid = true;
    snprintf(r.value, sizeof r.value, "$%.2f", d["c"].as<double>());
    if (d["dp"].is<float>()) {
      float change = roundf(d["dp"].as<float>() * 100) / 100;
      if (change == 0)
        strcpy(r.detail, "0.00% today");
      else {
        r.detailColor = change < 0 ? ST77XX_RED : ST77XX_GREEN;
        snprintf(r.detail, sizeof r.detail, "%+.2f%% today", change);
      }
    }
  } else
    strcpy(r.value, "No data");
  h.end();
  resolveReading(r, lastGood[i], valid, millis());
  if (i)
    Serial.printf("Stock %s: %s %s (RGB565 %04X)\n",
                  cfg["symbol"].as<const char *>(), r.value, r.detail, r.detailColor);
  else
    Serial.printf("Weather: %s %s\n", r.value, r.detail);
  xQueueOverwrite(results[i], &r);
  return valid ? FetchResult::Success : FetchResult::Failed;
}
void worker(void *) {
  uint32_t weatherStart = 0, weatherWait = 0;
  uint32_t stockStart = 0;
  int previousPeriod = 0;
  bool stockFailed = false;
  for (;;) {
    time_t now = time(nullptr);
    if (WiFi.isConnected() && now > 1700000000) {
      const int period = market::pollSeconds(now);
      const bool stocks = enabled(2);
      // Start-to-start timing avoids adding network latency to every period.
      // Refresh on session transitions, but respect backoff after errors.
      if (stocks && (!previousPeriod ||
          (!stockFailed && previousPeriod != period) ||
          millis() - stockStart >= (stockFailed ? 60000u : period * 1000u))) {
        stockStart = millis();
        previousPeriod = period;
        Serial.printf("Quote request %lu ms, target %d s\n",
                      (unsigned long)stockStart, period);
        auto outcome = fetch(1);
        if (outcome == FetchResult::RetryConnection) {
          delay(1500);
          outcome = fetch(1, true);
        }
        stockFailed = outcome != FetchResult::Success;
      }
      // Keep TLS requests serial on the ESP32. Leave room for the next quote
      // by starting weather shortly after a quote during the trading session.
      if (enabled(1) && millis() - weatherStart >= weatherWait &&
          (!stocks || period == 60 || stockFailed || millis() - stockStart < 7000 ||
           millis() - weatherStart >= weatherWait + 30000)) {
        weatherStart = millis();
        weatherWait = fetch(0) == FetchResult::Success ? 900000 : 60000;
      }
    }
    delay(250);
  }
}

void drawWifiQr(esp_qrcode_handle_t qr) {
  const int modules = esp_qrcode_get_size(qr);
  const int scale = 148 / (modules + 8); // Four white modules on each side.
  const int edge = (modules + 8) * scale;
  const int left = 80 - edge / 2;
  const int top = 100 - edge / 2;
  lcd.fillRect(left, top, edge, edge, ST77XX_WHITE);
  for (int y = 0; y < modules; ++y)
    for (int x = 0; x < modules; ++x)
      if (esp_qrcode_get_module(qr, x, y))
        lcd.fillRect(left + (x + 4) * scale, top + (y + 4) * scale,
                     scale, scale, ST77XX_BLACK);
}

String scanChoices() {
  int found = WiFi.scanNetworks();
  DynamicJsonDocument networks(2048);
  JsonArray list = networks.to<JsonArray>();
  for (int i = 0; i < found && list.size() < 24; i++) {
    String name = WiFi.SSID(i);
    if (!name.length())
      continue;
    bool duplicate = false;
    for (JsonVariant item : list)
      if (item == name)
        duplicate = true;
    if (!duplicate)
      list.add(name);
  }
  WiFi.scanDelete();
  String choices;
  serializeJson(networks, choices);
  return choices;
}

void startPortal(const String &choices) {
  token = String(esp_random(), HEX) + String(esp_random(), HEX);
  web.on("/networks", HTTP_GET, [choices]() {
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "application/json", choices);
  });
  web.on("/", HTTP_GET, [] {
    web.sendHeader("Cache-Control", "no-store");
    web.send_P(200, "text/html", html);
  });
  web.on("/settings", HTTP_GET, [] {
    DynamicJsonDocument out(2048);
    out.set(cfg);
    out.remove("seconds"); // Older saved configurations
    out.remove("pass");
    out.remove("key");
    out["hasKey"] = (cfg["key"] | "")[0] != '\0';
    out["token"] = token;
    String json;
    serializeJson(out, json);
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "application/json", json);
  });
  web.on("/save", HTTP_POST, [] {
    auto bad = [](String msg) { web.send(400, "text/plain", msg); };
    if (web.arg("token") != token)
      return bad("Reload setup.");
    if (web.arg("pass").isEmpty() && !web.hasArg("open") &&
        cfg["ssid"] != web.arg("ssid"))
      return bad("Enter the password for this network or select Open network.");
    DynamicJsonDocument next(2048);
    for (auto k : {"ssid", "city", "symbol", "tz", "pass", "key"}) {
      String v = web.arg(k);
      if (String(k) == "symbol") {
        v.trim();
        v.toUpperCase();
      }
      if (String(k) == "key" || String(k) == "tz")
        v.trim();
      if ((String(k) == "pass" || String(k) == "key") && !v.length() &&
          cfg.containsKey(k))
        v = cfg[k].as<String>();
      if (String(k) == "pass" && web.hasArg("open"))
        v = "";
      if (String(k) == "key" && web.hasArg("clear"))
        v = "";
      if (v.length() > 64 || v.indexOf('\r') >= 0 || v.indexOf('\n') >= 0)
        return bad("Invalid field");
      next[k] = v;
    }
    if (web.arg("ssid").isEmpty() || web.arg("ssid").length() > 32 ||
        !(next["tz"] | "")[0] || web.arg("city").length() > 24)
      return bad("Check network, location and time zone.");
    int count = 0;
    for (auto k : names) {
      next[k] = web.hasArg(k);
      count += web.hasArg(k);
    }
    if (!count)
      return bad("Enable a widget.");
    String startup = web.arg("startup");
    if (!startup.isEmpty()) {
      bool valid = false;
      for (auto name : names)
        if (startup == name && web.hasArg(name))
          valid = true;
      if (!valid)
        return bad("Choose an enabled startup screen.");
      next["startup"] = startup;
    }
    String symbol = next["symbol"].as<String>();
    if (web.hasArg("Stock") &&
        (!(next["key"] | "")[0] || symbol.isEmpty()))
      return bad("Stock needs a ticker and Finnhub key.");
    if (symbol.length() > 12)
      return bad("Ticker must be at most 12 characters.");
    for (unsigned char ch : symbol)
      if (!isalnum(ch) && ch != '.' && ch != '-')
        return bad("Invalid ticker");
    for (auto k : {"lat", "lon"}) {
      String s = web.arg(k);
      char *end;
      double x = strtod(s.c_str(), &end);
      if (!s.length() || *end || !isfinite(x) ||
          abs(x) > (String(k) == "lat" ? 90 : 180))
        return bad("Check coordinates.");
      next[k] = x;
    }
    next["fahrenheit"] = web.hasArg("fahrenheit");
    String json;
    serializeJson(next, json);
    if (next.overflowed() || json.length() != measureJson(next) ||
        prefs.putString("config", json) != json.length())
      return bad("Save failed");
    web.send(200, "text/plain", "Saved. Reconnecting to Wi-Fi...");
    delay(800);
    ESP.restart();
  });
  web.begin();
}

void portal() {
  configuring = true;
  lcd.fillScreen(bg);
  line(106, "Scanning Wi-Fi...", 2);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  String choices = scanChoices();
  WiFi.mode(WIFI_AP);
  char pass[16];
  snprintf(pass, sizeof pass, "%08X%04X", esp_random(), esp_random() & 65535);
  String ssid = "Widget-" + String(uint32_t(ESP.getEfuseMac() >> 32), HEX);
  WiFi.softAP(ssid.c_str(), pass);
  lcd.fillScreen(bg);
  // The generated network name and hex key contain no Wi-Fi QR delimiters.
  String payload = "WIFI:T:WPA;S:" + ssid + ";P:" + pass + ";;";
  esp_qrcode_config_t qr = {drawWifiQr, 4, ESP_QRCODE_ECC_MED};
  if (esp_qrcode_generate(&qr, payload.c_str()) == ESP_OK) {
    line(4, "Scan to join Wi-Fi", 2, accent[0]);
    lcd.setCursor(164, 49);
    lcd.print("Network");
    lcd.setTextColor(ST77XX_WHITE);
    lcd.setCursor(164, 72);
    lcd.print(ssid);
    lcd.setTextColor(accent[0]);
    lcd.setCursor(164, 109);
    lcd.print("Password");
    lcd.setTextColor(ST77XX_WHITE);
    lcd.setCursor(164, 132);
    lcd.print(pass);
  } else {
    line(14, "SETUP", 3, accent[0]);
    line(65, "Join " + ssid, 2);
    line(99, String("Key ") + pass, 2);
  }
  line(187, "Open http://192.168.4.1", 2, accent[1]);
  line(219, "Reset to exit without saving", 1);
  startPortal(choices);
}

bool both() { return !digitalRead(36) && !digitalRead(39); }
void setup() {
  Serial.begin(115200);
  pinMode(36, INPUT);
  pinMode(39, INPUT);
  for (int pin : {13, 33, 25}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  SPI.begin(18, 19, 23);
  lcd.init(240, 320);
  lcd.setSPISpeed(24000000);
  lcd.invertDisplay(false);
  lcd.setRotation(3);
  lcd.setTextWrap(false);
  prefs.begin("dashboard", false);
  WiFi.persistent(false);
  bool force = prefs.getBool("setup", false);
  if (force)
    prefs.remove("setup");
  if (deserializeJson(cfg, prefs.getString("config")) || both() || force)
    return portal();
  // A partial or older configuration must never leave navigation with no pages.
  int first = -1;
  for (int i = 0; i < 4; ++i) {
    if (!enabled(i))
      continue;
    if (first < 0)
      first = i;
    if (cfg["startup"] == names[i])
      first = i;
  }
  if (first < 0 || !(cfg["ssid"] | "")[0] || !(cfg["tz"] | "")[0])
    return portal();
  lcd.fillScreen(bg);
  line(90, "Joining Wi-Fi", 3);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg["ssid"].as<const char *>(), cfg["pass"].as<const char *>());
  while (!WiFi.isConnected()) {
    if (both() || millis() > 25000)
      return portal();
    delay(50);
  }
  configTzTime(cfg["tz"], "pool.ntp.org", "time.google.com");
  lcd.fillScreen(bg);
  line(85, "Setup at", 3, accent[0]);
  line(135, "http://" + WiFi.localIP().toString(), 2);
  startPortal(scanChoices());
  for (auto &q : results)
    q = xQueueCreate(1, sizeof(Reading));
  page = first;
  draw();
  xTaskCreate(worker, "feeds", 12288, nullptr, 1, nullptr);
}
// Resolve a gesture on release so a staggered A+B press never changes pages.
int navigationStep(uint8_t buttons, uint32_t now) {
  static uint8_t sample = 0, stable = 0, gesture = 0;
  static uint32_t since = 0;
  if (buttons != sample) {
    sample = buttons;
    since = now;
  }
  if (now - since < 25)
    return 0;
  if (stable != sample) {
    stable = sample;
    if (!stable) {
      int step = gesture == 1 ? -1 : gesture == 2 ? 1 : 0;
      gesture = 0;
      return step;
    }
    gesture |= stable;
  }
  if (stable == 3 && now - since >= 1500) {
    prefs.putBool("setup", true);
    ESP.restart();
  }
  return 0;
}

void loop() {
  web.handleClient();
  if (configuring) {
    delay(2);
    return;
  }
  static uint32_t paint = 0;
  uint8_t buttons = (!digitalRead(36) ? 1 : 0) | (!digitalRead(39) ? 2 : 0);
  int step = navigationStep(buttons, millis());
  bool refresh = false;
  if (step) {
    advance(step);
    refresh = true;
  }
  for (int i = 0; i < 2; i++)
    if (xQueueReceive(results[i], &data_[i], 0) && page == i + 1)
      refresh = true;
  if (refresh || millis() - paint >= (page == 0 || page == 2 ? 1000u : 10000u)) {
    draw();
    paint = millis();
  }
  delay(15);
}
