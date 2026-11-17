#include "powertest.h"
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// Lasttest für den Lastausgang (GPIO 18, BC337). Nur in der Wartung (WLAN an) aktiv.
// Webseite: /powertest/ (data/powertest/), WebSocket: /powertest/ws.
// Nach dem Start ist der Ausgang immer AUS. Gespeichert werden nur Modus und Werte,
// der Modus wird beim Start nicht übernommen.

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
constexpr uint32_t STATE_INTERVAL_MS = 500;

enum class Mode : uint8_t { Off, On, Pulse };

struct Settings {
  Mode mode = Mode::Off;
  uint32_t pulseMs = PULSE_DEFAULT_MS;
  uint32_t pauseMs = PAUSE_DEFAULT_MS;
  uint32_t intervalMs = LOAD_PULSE_INTERVAL_MS;
};

Settings cfg;
bool outOn = false;
uint32_t phaseStart = 0;
uint32_t lastStateMs = 0;

AsyncWebSocket ws("/powertest/ws");

const char* modeName(Mode m) {
  switch (m) {
    case Mode::On:    return "on";
    case Mode::Pulse: return "pulse";
    default:          return "off";
  }
}

bool parseMode(const char* s, Mode& out) {
  if (strcmp(s, "off") == 0)        out = Mode::Off;
  else if (strcmp(s, "on") == 0)    out = Mode::On;
  else if (strcmp(s, "pulse") == 0) out = Mode::Pulse;
  else return false;
  return true;
}

uint32_t clampU(int32_t v, uint32_t lo, uint32_t hi) {
  if (v < (int32_t)lo) return lo;
  if (v > (int32_t)hi) return hi;
  return (uint32_t)v;
}

void setOutput(bool on) {
  if (on != outOn) {
    Serial.printf("Lasttest: Lastausgang %s\n", on ? "EIN" : "AUS");
  }
  outOn = on;
  digitalWrite(PIN_LOAD_PULSE, on ? HIGH : LOW);
}

// Moduswechsel. Das Pulsmuster beginnt mit einem Puls.
void setMode(Mode m) {
  cfg.mode = m;
  phaseStart = millis();
  setOutput(m == Mode::On || m == Mode::Pulse);
}

// Pulserzeugung. Der Ausgang läuft in einer eigenen Task, damit Messung und LoRa
// in der Hauptschleife (DS18B20 ca. 750 ms) die Pulse nicht verzerren.
void updateOutput() {
  if (cfg.mode != Mode::Pulse) return;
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
  Mode m;
  if (parseMode(o["mode"] | "", m)) s.mode = m;
  if (o["pulse_ms"].is<int32_t>()) s.pulseMs = clampU(o["pulse_ms"].as<int32_t>(), PULSE_MIN_MS, PULSE_MAX_MS);
  if (o["pause_ms"].is<int32_t>()) s.pauseMs = clampU(o["pause_ms"].as<int32_t>(), PAUSE_MIN_MS, PAUSE_MAX_MS);
  if (o["interval_ms"].is<int32_t>()) s.intervalMs = clampU(o["interval_ms"].as<int32_t>(), INTERVAL_MIN_MS, INTERVAL_MAX_MS);
}

// Live-Änderung aus dem Frontend (nicht gespeichert)
void applyLive(JsonObjectConst o) {
  Mode old = cfg.mode;
  readValues(o, cfg);
  if (cfg.mode != old) setMode(cfg.mode);
}

bool saveSettings() {
  File f = LittleFS.open(PARAMS_FILE, "w");
  if (!f) return false;
  JsonDocument doc;
  doc["mode"] = modeName(cfg.mode);
  doc["pulse_ms"] = cfg.pulseMs;
  doc["pause_ms"] = cfg.pauseMs;
  doc["interval_ms"] = cfg.intervalMs;
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}

String stateJson() {
  JsonDocument doc;
  doc["type"] = "state";
  doc["mode"] = modeName(cfg.mode);
  doc["pulse_ms"] = cfg.pulseMs;
  doc["pause_ms"] = cfg.pauseMs;
  doc["interval_ms"] = cfg.intervalMs;
  doc["out"] = outOn;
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
    Serial.printf("Lasttest speichern: %s\n", ok ? "ok" : "FEHLER");
    ws.textAll(resultJson("save", ok));
    ws.textAll(stateJson());
  } else if (strcmp(type, "factory") == 0) {
    cfg = Settings{};
    setMode(cfg.mode);
    bool ok = saveSettings();
    Serial.printf("Lasttest Werkseinstellung: %s\n", ok ? "ok" : "FEHLER");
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
    updateOutput();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

void begin() {
  // Pulserzeugung starten (eigene Task, unabhängig von loop())
  xTaskCreatePinnedToCore(pulseTask, "powertest", 3072, nullptr, 2, nullptr, 0);

  // Werte laden, Modus bewusst auf AUS setzen
  cfg = Settings{};
  setOutput(false);
  File f = LittleFS.open(PARAMS_FILE, "r");
  if (!f) return;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return;
  readValues(doc.as<JsonObjectConst>(), cfg);
  cfg.mode = Mode::Off;
}

void loop(uint32_t nowMs) {
  ws.cleanupClients();
  if (nowMs - lastStateMs >= STATE_INTERVAL_MS) {
    lastStateMs = nowMs;
    if (ws.count() > 0) ws.textAll(stateJson());
  }
}

bool active() {
  return cfg.mode != Mode::Off;
}

uint32_t loadPulseIntervalMs() {
  return cfg.intervalMs;
}

void stop() {
  cfg.mode = Mode::Off;
  setOutput(false);
  // Verbindungen schliessen, sonst zeigt die Seite nach dem Schlafen weiter „verbunden“
  ws.closeAll();
}

}  // namespace powertest
