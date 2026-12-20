#include "powertest.h"
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include "config.h"
#include "slog.h"
#include "hw.h"
#include <driver/rtc_io.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

// Lastausgang (GPIO 4, BC337) und WLAN-Lastpuls.
// - Lastpuls-Takt: alle intervalMs ein Puls von loadPulseMs, in allen Betriebsarten.
//   Lastquelle wählbar: Pin 4, WLAN oder beide. Beim WLAN-Puls ist das Funkmodul für
//   die Pulsdauer eingeschaltet und sucht aktiv nach Netzen (Sendespitzen 150–250 mA).
//   Der WLAN-Puls entfällt, sobald die Wartung das WLAN belegt (reserveWifi).
// - Lasttest (EIN oder Pulsmuster): nur in der Wartung (WLAN an), hat Vorrang vor dem Takt
//   und schaltet immer Pin 4.
//   Webseite: /powertest/ (data/powertest/), WebSocket: /powertest/ws.
// Der Modus des Lasttests wird gespeichert, beim Start aber nicht übernommen.

namespace {

constexpr char     PARAMS_FILE[] = "/powertest.json";
constexpr uint32_t PULSE_MIN_MS = 10;
constexpr uint32_t PULSE_MAX_MS = 60000;
constexpr uint32_t PAUSE_MIN_MS = 10;
constexpr uint32_t PAUSE_MAX_MS = 600000;
constexpr uint32_t PULSE_DEFAULT_MS = 50;
constexpr uint32_t PAUSE_DEFAULT_MS = 10000;
constexpr uint32_t INTERVAL_MIN_MS = 1000;
constexpr uint32_t INTERVAL_MAX_MS = 60000;
constexpr uint32_t LOAD_PULSE_MIN_MS = 10;
constexpr uint32_t LOAD_PULSE_MAX_MS = 5000;  // zusätzlich höchstens das halbe Intervall
constexpr uint32_t STATE_INTERVAL_MS = 500;
constexpr uint32_t WIFI_SCAN_MS_PER_CHANNEL = 100;  // aktive Suche: Probe-Requests je Kanal

enum class TestMode : uint8_t { Off, On, Pulse };

// Lastquelle des Lastpuls-Takts (Werte bleiben im RTC-Speicher gültig)
enum class LoadSource : uint8_t { Pin = 0, Wifi = 1, Both = 2 };

struct Settings {
  TestMode mode = TestMode::Off;
  uint32_t pulseMs = PULSE_DEFAULT_MS;
  uint32_t pauseMs = PAUSE_DEFAULT_MS;
  uint32_t intervalMs = LOAD_PULSE_INTERVAL_MS;
  uint32_t loadPulseMs = LOAD_PULSE_MS;
  LoadSource source = LoadSource::Wifi;  // Standard: nur WLAN-Puls
};

// Gespeicherte Takt-Werte, über Deep-Sleep erhalten. Damit sind Pulsdauer und Lastquelle
// beim Timer-Aufwachen schon bekannt, bevor LittleFS bereit ist.
RTC_DATA_ATTR uint32_t rtcIntervalMs = LOAD_PULSE_INTERVAL_MS;
RTC_DATA_ATTR uint32_t rtcLoadPulseMs = LOAD_PULSE_MS;
RTC_DATA_ATTR uint8_t rtcSource = (uint8_t)LoadSource::Wifi;

Settings cfg;
volatile bool outOn = false;      // Lastpuls (oder Lasttest) aktiv, LED folgt
volatile bool wifiWant = false;   // WLAN-Puls gewünscht (von setOutput gesetzt)
volatile bool wifiActive = false; // WLAN-Task hat das Funkmodul eingeschaltet
bool wifiReserved = false; // Wartung nutzt das WLAN: kein WLAN-Puls mehr
bool halted = false;       // vor dem Deep-Sleep: Ausgang bleibt AUS
uint32_t phaseStart = 0;   // Beginn der laufenden Phase im Pulsmuster
int64_t lastPulseUs = 0;   // esp_timer-Zeit beim Beginn des letzten Lastpulses

// Schützt cfg und den Ausgang: Puls-Task, Webserver-Task und Hauptprogramm greifen zu
SemaphoreHandle_t mtx = nullptr;

struct Lock {
  Lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mtx); }
};

uint32_t lastStateMs = 0;

AsyncWebSocket ws("/powertest/ws");

const char* modeName(TestMode m) {
  switch (m) {
    case TestMode::On:    return "on";
    case TestMode::Pulse: return "pulse";
    default:          return "off";
  }
}

bool parseMode(const char* s, TestMode& out) {
  if (strcmp(s, "off") == 0)        out = TestMode::Off;
  else if (strcmp(s, "on") == 0)    out = TestMode::On;
  else if (strcmp(s, "pulse") == 0) out = TestMode::Pulse;
  else return false;
  return true;
}

const char* sourceName(LoadSource s) {
  switch (s) {
    case LoadSource::Wifi: return "wifi";
    case LoadSource::Both: return "both";
    default:               return "pin";
  }
}

bool parseSource(const char* s, LoadSource& out) {
  if (strcmp(s, "pin") == 0)       out = LoadSource::Pin;
  else if (strcmp(s, "wifi") == 0) out = LoadSource::Wifi;
  else if (strcmp(s, "both") == 0) out = LoadSource::Both;
  else return false;
  return true;
}

LoadSource sourceFromRtc(uint8_t v) {
  return v <= (uint8_t)LoadSource::Both ? (LoadSource)v : LoadSource::Wifi;
}

bool usesPin(LoadSource s)  { return s != LoadSource::Wifi; }
bool usesWifi(LoadSource s) { return s != LoadSource::Pin; }

uint32_t clampU(int32_t v, uint32_t lo, uint32_t hi) {
  if (v < (int32_t)lo) return lo;
  if (v > (int32_t)hi) return hi;
  return (uint32_t)v;
}

// Lastpuls ein/aus (nur mit Lock, ausser in startCycle vor dem Start der Tasks).
// Der Lasttest schaltet immer Pin 4, der Takt die gewählte Lastquelle.
void setOutput(bool on) {
  const bool test = cfg.mode != TestMode::Off;
  if (on != outOn && test) {  // der normale Takt wird nicht gemeldet
    slog::out.printf("Lasttest: Lastausgang %s\n", on ? "EIN" : "AUS");
  }
  outOn = on;
  const bool pin = on && (test || usesPin(cfg.source));
  wifiWant = on && !test && usesWifi(cfg.source) && !wifiReserved && !halted;
  digitalWrite(PIN_LOAD_PULSE, pin ? HIGH : LOW);
  hw::setLedLoad(on);  // Onboard-LED zeigt den Lastpuls
}

// Moduswechsel (nur mit Lock). Das Pulsmuster beginnt mit einem Puls.
// Nach dem Lasttest folgt der nächste Lastpuls nach einem ganzen Intervall.
void setMode(TestMode m) {
  slog::out.printf("Lasttest: Modus %s\n", modeName(m));
  cfg.mode = m;
  phaseStart = millis();
  lastPulseUs = esp_timer_get_time();
  setOutput(m == TestMode::On || m == TestMode::Pulse);
}

// Lastpuls-Takt im Normalbetrieb. Das Intervall zählt ab Pulsbeginn.
void updateCycle() {
  const int64_t now = esp_timer_get_time();
  const int64_t el = now - lastPulseUs;
  if (outOn) {
    if (el >= (int64_t)cfg.loadPulseMs * 1000LL) setOutput(false);
  } else if (el >= (int64_t)cfg.intervalMs * 1000LL) {
    lastPulseUs = now;
    setOutput(true);
  }
}

// Pulserzeugung (nur mit Lock). Der Ausgang läuft in einer eigenen Task, damit Jigging,
// Messung und LoRa (DS18B20 ca. 750 ms) die Pulse nicht verzerren.
void updateOutput() {
  if (halted) return;
  if (cfg.mode == TestMode::Off) {
    updateCycle();
    return;
  }
  if (cfg.mode != TestMode::Pulse) return;
  uint32_t el = millis() - phaseStart;
  if (outOn && el >= cfg.pulseMs) {
    setOutput(false);
    phaseStart = millis();
  } else if (!outOn && el >= cfg.pauseMs) {
    setOutput(true);
    phaseStart = millis();
  }
}

// Bekannte Felder aus o in s übernehmen, Werte auf den erlaubten Bereich begrenzen
void readValues(JsonObjectConst o, Settings& s) {
  TestMode m;
  if (parseMode(o["mode"] | "", m)) s.mode = m;
  LoadSource src;
  if (parseSource(o["load_source"] | "", src)) s.source = src;
  if (o["pulse_ms"].is<int32_t>()) s.pulseMs = clampU(o["pulse_ms"].as<int32_t>(), PULSE_MIN_MS, PULSE_MAX_MS);
  if (o["pause_ms"].is<int32_t>()) s.pauseMs = clampU(o["pause_ms"].as<int32_t>(), PAUSE_MIN_MS, PAUSE_MAX_MS);
  if (o["interval_ms"].is<int32_t>()) s.intervalMs = clampU(o["interval_ms"].as<int32_t>(), INTERVAL_MIN_MS, INTERVAL_MAX_MS);
  if (o["load_pulse_ms"].is<int32_t>()) s.loadPulseMs = clampU(o["load_pulse_ms"].as<int32_t>(), LOAD_PULSE_MIN_MS, LOAD_PULSE_MAX_MS);
  // Zwischen den Pulsen muss eine Pause bleiben
  if (s.loadPulseMs > s.intervalMs / 2) s.loadPulseMs = s.intervalMs / 2;
}

// Live-Änderung aus dem Frontend (nicht gespeichert)
void applyLive(JsonObjectConst o) {
  Lock lock;
  Settings s = cfg;
  readValues(o, s);
  const bool modeChanged = s.mode != cfg.mode;
  cfg = s;
  if (modeChanged) setMode(s.mode);
  else setOutput(outOn);  // geänderte Lastquelle wirkt auch auf einen laufenden Puls
}

bool saveSettings() {
  File f = LittleFS.open(PARAMS_FILE, "w");
  if (!f) return false;
  JsonDocument doc;
  doc["mode"] = modeName(cfg.mode);
  doc["pulse_ms"] = cfg.pulseMs;
  doc["pause_ms"] = cfg.pauseMs;
  doc["interval_ms"] = cfg.intervalMs;
  doc["load_pulse_ms"] = cfg.loadPulseMs;
  doc["load_source"] = sourceName(cfg.source);
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  if (ok) {
    rtcIntervalMs = cfg.intervalMs;
    rtcLoadPulseMs = cfg.loadPulseMs;
    rtcSource = (uint8_t)cfg.source;
  }
  return ok;
}

String stateJson() {
  JsonDocument doc;
  doc["type"] = "state";
  doc["mode"] = modeName(cfg.mode);
  doc["pulse_ms"] = cfg.pulseMs;
  doc["pause_ms"] = cfg.pauseMs;
  doc["interval_ms"] = cfg.intervalMs;
  doc["load_pulse_ms"] = cfg.loadPulseMs;
  doc["load_source"] = sourceName(cfg.source);
  doc["out"] = (bool)outOn;
  doc["wifi_out"] = (bool)wifiActive;
  doc["wifi_reserved"] = wifiReserved;
  String s;
  serializeJson(doc, s);
  return s;
}

String resultJson(const char* what, bool ok) {
  JsonDocument doc;
  doc["type"] = "result";
  doc["what"] = what;
  doc["ok"] = ok;
  String s;
  serializeJson(doc, s);
  return s;
}

void onCommand(uint8_t* data, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len)) return;
  const char* type = doc["type"] | "";

  if (strcmp(type, "get") == 0) {
    ws.textAll(stateJson());
  } else if (strcmp(type, "set") == 0) {
    applyLive(doc.as<JsonObjectConst>());
    ws.textAll(stateJson());
  } else if (strcmp(type, "save") == 0) {
    bool ok = saveSettings();
    slog::out.printf("Lasttest speichern: %s\n", ok ? "ok" : "FEHLER");
    ws.textAll(resultJson("save", ok));
    ws.textAll(stateJson());
  } else if (strcmp(type, "factory") == 0) {
    {
      Lock lock;
      cfg = Settings{};
      setMode(cfg.mode);
    }
    bool ok = saveSettings();
    slog::out.printf("Lasttest Werkseinstellung: %s\n", ok ? "ok" : "FEHLER");
    ws.textAll(resultJson("factory", ok));
    ws.textAll(stateJson());
  }
}

void onEvent(AsyncWebSocket* /*server*/, AsyncWebSocketClient* client, AwsEventType type,
             void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      client->text(stateJson());
      break;
    case WS_EVT_DATA: {
      AwsFrameInfo* info = (AwsFrameInfo*)arg;
      if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
        onCommand(data, len);
      }
      break;
    }
    default:
      break;
  }
}

}  // namespace

namespace powertest {

void attach(AsyncWebServer& server) {
  ws.onEvent(onEvent);
  server.addHandler(&ws);
  server.serveStatic("/powertest/", LittleFS, "/powertest/").setDefaultFile("index.html");
}

void pulseTask(void*) {
  for (;;) {
    {
      Lock lock;
      updateOutput();
    }
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

// WLAN-Puls in eigener Task: Ein- und Ausschalten des Funkmoduls dauert einige 100 ms
// und soll den Takt von Pin 4 nicht verzögern. Während des Pulses läuft eine aktive
// Netzsuche nach der anderen, die Probe-Requests erzeugen die Stromspitzen.
void wifiTask(void*) {
  for (;;) {
    bool start = false;
    bool stop = false;
    {
      // Entscheidung unter Lock, damit reserveWifi() keinen Start verpasst
      Lock lock;
      if (wifiWant && !wifiActive) {
        wifiActive = true;
        start = true;
      } else if (!wifiWant && wifiActive) {
        stop = true;
      }
    }
    if (start) {
      WiFi.mode(WIFI_STA);
      WiFi.scanNetworks(true, false, false, WIFI_SCAN_MS_PER_CHANNEL);
    } else if (stop) {
      esp_wifi_scan_stop();  // laufende Suche sauber beenden
      WiFi.scanDelete();
      WiFi.mode(WIFI_OFF);
      wifiActive = false;
    } else if (wifiActive && WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
      // Suche fertig (oder fehlgeschlagen): nächste starten, solange der Puls läuft
      WiFi.scanDelete();
      WiFi.scanNetworks(true, false, false, WIFI_SCAN_MS_PER_CHANNEL);
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void startCycle(bool pulseNow) {
  cfg.intervalMs = rtcIntervalMs;
  cfg.loadPulseMs = rtcLoadPulseMs;
  cfg.source = sourceFromRtc(rtcSource);

  // Im Deep-Sleep wird der Pin nach GND gezogen (BC337 bleibt sicher gesperrt)
  pinMode(PIN_LOAD_PULSE, OUTPUT);
  rtc_gpio_pulldown_en((gpio_num_t)PIN_LOAD_PULSE);
  rtc_gpio_pullup_dis((gpio_num_t)PIN_LOAD_PULSE);
  lastPulseUs = esp_timer_get_time();
  setOutput(pulseNow);

  // Pulserzeugung in eigener Task, unabhängig von setup() und loop()
  mtx = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(pulseTask, "powertest", 3072, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(wifiTask, "loadwifi", 4096, nullptr, 1, nullptr, 0);
}

void begin() {
  // Werte laden, Modus bewusst auf AUS lassen. Ein laufender Lastpuls läuft weiter.
  Settings s;
  File f = LittleFS.open(PARAMS_FILE, "r");
  if (f) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (!err) readValues(doc.as<JsonObjectConst>(), s);
  }
  s.mode = TestMode::Off;

  Lock lock;
  cfg = s;
  rtcIntervalMs = s.intervalMs;
  rtcLoadPulseMs = s.loadPulseMs;
  rtcSource = (uint8_t)s.source;
  setOutput(outOn);  // Lastquelle aus der Datei auf einen laufenden Puls anwenden
}

void loop(uint32_t nowMs) {
  ws.cleanupClients();
  if (nowMs - lastStateMs >= STATE_INTERVAL_MS) {
    lastStateMs = nowMs;
    if (ws.count() > 0) ws.textAll(stateJson());
  }
}

bool outputOn() {
  return outOn;
}

bool tryHalt() {
  Lock lock;
  // Falls die Webseite nach endTest() noch einen Modus gesetzt hat
  if (cfg.mode != TestMode::Off) setMode(TestMode::Off);
  if (outOn || wifiActive) return false;  // auch das Abschalten des WLAN-Pulses abwarten
  halted = true;
  return true;
}

void reserveWifi() {
  {
    Lock lock;
    wifiReserved = true;
    wifiWant = false;
  }
  while (wifiActive) delay(2);  // laufenden WLAN-Puls abschalten lassen
}

int64_t sinceLastPulseUs() {
  Lock lock;
  return esp_timer_get_time() - lastPulseUs;
}

uint32_t loadPulseIntervalMs() {
  return cfg.intervalMs;
}

void endTest() {
  {
    Lock lock;
    if (cfg.mode != TestMode::Off) setMode(TestMode::Off);
  }
  // Verbindungen schliessen, sonst zeigt die Seite nach dem Schlafen weiter „verbunden“
  ws.closeAll();
}

}  // namespace powertest
